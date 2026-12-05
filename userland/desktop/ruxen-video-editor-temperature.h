/* Réglage léger de balance rouge/bleu, exécuté dans le fil vidéo GStreamer. */
#ifndef RUXEN_MONTAGE_TEMPERATURE_H
#define RUXEN_MONTAGE_TEMPERATURE_H
#include <gst/video/gstvideofilter.h>
typedef struct {
    GstVideoFilter parent;
    gint chaleur;
} RxTemperature;
typedef struct {
    GstVideoFilterClass parent;
} RxTemperatureClass;
G_DEFINE_TYPE(RxTemperature, rx_temperature, GST_TYPE_VIDEO_FILTER)
static void temperature_set(GObject *o, guint id, const GValue *val, GParamSpec *ps) {
    if (id == 1)
        g_atomic_int_set(&((RxTemperature *)o)->chaleur, (gint)(g_value_get_double(val) * 1000));
    else
        G_OBJECT_WARN_INVALID_PROPERTY_ID(o, id, ps);
}
static void temperature_get(GObject *o, guint id, GValue *val, GParamSpec *ps) {
    if (id == 1)
        g_value_set_double(val, g_atomic_int_get(&((RxTemperature *)o)->chaleur) / 1000.);
    else
        G_OBJECT_WARN_INVALID_PROPERTY_ID(o, id, ps);
}
static GstFlowReturn temperature_image(GstVideoFilter *filtre, GstVideoFrame *image) {
    double t = g_atomic_int_get(&((RxTemperature *)filtre)->chaleur) / 1000.;
    int w = GST_VIDEO_FRAME_WIDTH(image), h = GST_VIDEO_FRAME_HEIGHT(image),
        pas = GST_VIDEO_FRAME_PLANE_STRIDE(image, 0);
    guchar *pixels = GST_VIDEO_FRAME_PLANE_DATA(image, 0);
    for (int y = 0; y < h; y++) {
        guchar *p = pixels + y * pas;
        for (int x = 0; x < w; x++, p += 4) {
            p[0] = (guchar)CLAMP(p[0] * (1 + .25 * t), 0, 255);
            p[2] = (guchar)CLAMP(p[2] * (1 - .25 * t), 0, 255);
        }
    }
    return GST_FLOW_OK;
}
static void rx_temperature_class_init(RxTemperatureClass *klass) {
    GObjectClass *o = G_OBJECT_CLASS(klass);
    o->set_property = temperature_set;
    o->get_property = temperature_get;
    g_object_class_install_property(o, 1,
                                    g_param_spec_double("temperature", "Température",
                                                        "Balance chaude ou froide", -1, 1, 0,
                                                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
    GstElementClass *el = GST_ELEMENT_CLASS(klass);
    gst_element_class_set_static_metadata(el, "Température Ruxen", "Filter/Effect/Video",
                                          "Balance rouge et bleu", "Ruxen");
    GstCaps *caps = gst_caps_from_string("video/x-raw,format=RGBA");
    gst_element_class_add_pad_template(el, gst_pad_template_new("sink", GST_PAD_SINK, GST_PAD_ALWAYS, caps));
    gst_element_class_add_pad_template(el, gst_pad_template_new("src", GST_PAD_SRC, GST_PAD_ALWAYS, caps));
    gst_caps_unref(caps);
    GST_VIDEO_FILTER_CLASS(klass)->transform_frame_ip = temperature_image;
}
static void rx_temperature_init(RxTemperature *t) {
    t->chaleur = 0;
    gst_base_transform_set_in_place(GST_BASE_TRANSFORM(t), TRUE);
}
#endif
