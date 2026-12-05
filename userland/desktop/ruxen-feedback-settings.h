#include <fcntl.h>
#include <sys/ioctl.h>
#ifdef __linux__
#include <linux/input.h>
#endif
static void rx_setting_boolean(GObject *obj,GParamSpec *ps,gpointer key) {
  (void)ps;pref_set(key,gtk_switch_get_active(GTK_SWITCH(obj))?"1":"0");
}
static GtkWidget *rx_setting_pref_switch(const char *key,gboolean fallback) {
  GtkWidget *w=gtk_switch_new();char *v=pref_string(key,fallback?"1":"0");
  gtk_switch_set_active(GTK_SWITCH(w),strcmp(v,"0")!=0);g_free(v);
  g_signal_connect(w,"notify::active",G_CALLBACK(rx_setting_boolean),(gpointer)key);
  return w;
}
static gboolean rx_feedback_mute_apply(gpointer data) {
  const char *state=GPOINTER_TO_INT(data)?"mute":"unmute";
  GSubprocess *p=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,NULL,
      "/usr/bin/amixer","sset","Master",state,NULL);
  if(p)g_object_unref(p);
  return G_SOURCE_REMOVE;
}
static guint rx_feedback_mute_timer;
static gboolean rx_feedback_mute_later(gpointer data) {
  rx_feedback_mute_timer=0;return rx_feedback_mute_apply(data);
}
static void rx_feedback_mute_changed(GObject *obj,GParamSpec *ps,gpointer data) {
  (void)ps;(void)data;
  if(rx_feedback_mute_timer){g_source_remove(rx_feedback_mute_timer);rx_feedback_mute_timer=0;}
  gboolean muted=gtk_switch_get_active(GTK_SWITCH(obj));
  if(muted){rx_feedback_play(RX_FEEDBACK_MUTE);rx_feedback_mute_timer=g_timeout_add(140,rx_feedback_mute_later,GINT_TO_POINTER(TRUE));}
  else {rx_feedback_mute_apply(NULL);rx_feedback_play(RX_FEEDBACK_UNMUTE);}
}
static void rx_feedback_sample(GtkButton *b,gpointer data){(void)b;rx_feedback_play(GPOINTER_TO_INT(data));}
static guint rx_feedback_haptic_count(void){
#ifdef __linux__
  const char *dir="/dev/input";
  GDir *g=g_dir_open(dir,0,NULL);if(!g)return 0;
  guint count=0;const char *entry;
  while((entry=g_dir_read_name(g))){
    if(!g_str_has_prefix(entry,"event"))continue;
    char *path=g_build_filename(dir,entry,NULL);
    int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);g_free(path);if(fd<0)continue;
    unsigned char bits[(FF_MAX+8)/8]={0};
    if(ioctl(fd,EVIOCGBIT(EV_FF,sizeof bits),bits)>0&&(bits[FF_RUMBLE/8]&(1u<<(FF_RUMBLE%8))))count++;
    close(fd);
  }
  g_dir_close(g);return count;
#else
  return 0;
#endif
}
static void rx_feedback_controls(GtkWidget *body,const char *alsa){
  GtkWidget *group=settings_group(body,"Retours système");
  setting_row(group,"Sons système","Sons courts pour la Corbeille, le volume et la sourdine.",rx_setting_pref_switch("system-feedback-sounds",TRUE));
  setting_row(group,"Son de la Corbeille",NULL,choice("trash-feedback-style","paper",
    (const char *[]){"paper","breeze"},(const char *[]){"Papier doux","Souffle et petit clic"},2));
  GtkWidget *test=button("Écouter le son de la Corbeille",NULL);
  g_signal_connect(test,"clicked",G_CALLBACK(rx_feedback_sample),GINT_TO_POINTER(RX_FEEDBACK_TRASH));
  setting_row(group,"Essai sonore",NULL,test);
  if(alsa&&strstr(alsa,"Playback")){
    GtkWidget *mute=gtk_switch_new();gtk_switch_set_active(GTK_SWITCH(mute),strstr(alsa,"[off]")!=NULL);
    g_signal_connect(mute,"notify::active",G_CALLBACK(rx_feedback_mute_changed),NULL);
    setting_row(group,"Couper le son",NULL,mute);
  }
  guint n=rx_feedback_haptic_count();
  char *details=n?g_strdup_printf("%u périphérique(s) à vibration détecté(s). Activation non intégrée à cette version.",n):g_strdup("Aucun périphérique compatible accessible dans cette session.");
  GtkWidget *state=label(n?"Détecté":"Non détecté","muted");
  setting_row(group,"Retour haptique",details,state);g_free(details);
}
