/* Application Météo Ruxen : aucune requête au lancement ; données synthétiques
   uniquement sous RUXEN_WIDGETS_DEMO=1. */
#ifndef RUXEN_APP_WEATHER_H
#define RUXEN_APP_WEATHER_H
#include "ruxen-widget-weather.h"

typedef struct {
  GtkWidget *owner,*list,*search,*place,*subtitle,*temp,*summary,*feels,*sky;
  GtkWidget *metrics[3],*day_name[7],*day_icon[7],*day_temp[7];
  GtkWidget *hour_name[6],*hour_icon[6],*hour_temp[6],*details[4],*fetch;
  GSubprocess *process;
  guint timeout, saved;
  int city;
  gboolean demo, live;
} RxWeatherApp;
static const RxWeatherCity rx_wa_places[] = {
  {"Nancy","48.69","6.18"},{"Paris","48.86","2.35"},{"Lyon","45.76","4.84"},
  {"Strasbourg","48.57","7.75"},{"Libreville","0.39","9.45"},
  {"Bruxelles","50.85","4.35"},{"Montréal","45.50","-73.57"},
  {"Dakar","14.69","-17.45"},{"Genève","46.20","6.15"}
};
static const char *rx_wa_week[]={"Lun.","Mar.","Mer.","Jeu.","Ven.","Sam.","Dim."};
static const char rx_wa_python[] =
  "import datetime,json,math,sys,urllib.parse,urllib.request\n"
  "class NoRedirect(urllib.request.HTTPRedirectHandler):\n"
  " def redirect_request(self,*args,**kw): return None\n"
  "def num(v,lo,hi):\n"
  " if type(v) not in (int,float) or not math.isfinite(v) or not lo<=v<=hi: raise ValueError()\n"
  " return round(v)\n"
  "def val(obj,k,lo,hi):\n"
  " try: return str(num(obj[k],lo,hi))\n"
  " except (ValueError,TypeError,KeyError): return '-'\n"
  "def av(obj,k,i,lo,hi):\n"
  " try: return val({k:obj[k][i]},k,lo,hi)\n"
  " except (IndexError,KeyError,TypeError): return '-'\n"
  "def clock(v): return datetime.datetime.fromisoformat(v).strftime('%H:%M')\n"
  "args=dict(latitude=sys.argv[1],longitude=sys.argv[2],timezone='auto',forecast_days=7,temperature_unit='celsius',wind_speed_unit='kmh',current='temperature_2m,apparent_temperature,weather_code,is_day,relative_humidity_2m,wind_speed_10m,wind_direction_10m,surface_pressure',hourly='temperature_2m,weather_code,is_day,precipitation_probability,visibility,uv_index',daily='weather_code,temperature_2m_min,temperature_2m_max,sunrise,sunset')\n"
  "url='https://api.open-meteo.com/v1/forecast?'+urllib.parse.urlencode(args)\n"
  "with urllib.request.build_opener(NoRedirect).open(url,timeout=5) as res:\n"
  " data=res.read(131073)\n"
  " if len(data)>131072: raise ValueError()\n"
  " doc=json.loads(data)\n"
  "c,h,d=doc['current'],doc['hourly'],doc['daily']\n"
  "now=datetime.datetime.fromisoformat(c['time']); times=[datetime.datetime.fromisoformat(x) for x in h['time']]\n"
  "near=min(range(len(times)),key=lambda i:abs(times[i]-now)); after=[i for i,t in enumerate(times) if t>now][:6]\n"
  "print(clock(c['time']),val(c,'temperature_2m',-100,70),val(c,'apparent_temperature',-120,90),val(c,'weather_code',0,99),val(c,'is_day',0,1),val(c,'relative_humidity_2m',0,100),val(c,'wind_speed_10m',0,380),val(c,'wind_direction_10m',0,360),av(h,'precipitation_probability',near,0,100),val(c,'surface_pressure',300,1100),av(h,'visibility',near,0,100000),av(h,'uv_index',near,0,30),clock(d['sunrise'][0]),clock(d['sunset'][0]),sep='\\t')\n"
  "for i in range(7):\n"
  " print(datetime.date.fromisoformat(d['time'][i]).weekday(),av(d,'weather_code',i,0,99),av(d,'temperature_2m_min',i,-100,70),av(d,'temperature_2m_max',i,-100,70),sep='\\t')\n"
  "for i in after:\n"
  " print(times[i].hour,av(h,'weather_code',i,0,99),av(h,'is_day',i,0,1),av(h,'temperature_2m',i,-100,70),sep='\\t')\n";

static GtkWidget *rx_wa_label(const char *text, const char *cls, float align) {
  GtkWidget *w=gtk_label_new(text);
  gtk_label_set_xalign(GTK_LABEL(w),align);
  if (cls) rx_utility_class(w,cls);
  gtk_label_set_ellipsize(GTK_LABEL(w),PANGO_ELLIPSIZE_END);
  return w;
}
static void rx_wa_set(GtkWidget *w, const char *s) { gtk_label_set_text(GTK_LABEL(w),s); }
static GtkWidget *rx_wa_icon(const char *name,int size) {
  GtkWidget *w=gtk_image_new_from_icon_name(name,GTK_ICON_SIZE_MENU);
  gtk_image_set_pixel_size(GTK_IMAGE(w),size);
  return w;
}
static void rx_wa_style(void) {
  static gboolean installed;
  if (installed) return;
  installed=TRUE;
  GtkCssProvider *p=gtk_css_provider_new();
  gtk_css_provider_load_from_data(p,
    ".rx-app-weather .rx-wa-temp {font-size:52px;font-weight:700;}"
    ".rx-app-weather .rx-wa-place {font-size:27px;font-weight:700;}"
    ".rx-app-weather .rx-wa-section {font-size:15px;font-weight:700;}"
    ".rx-app-weather .rx-wa-tile {padding:8px 4px;}"
    ".rx-app-weather .rx-wa-today {border:1px solid #d5a255;}"
    ".rx-app-weather .rx-wa-reading {font-weight:600;}"
    ".rx-app-weather .rx-wa-legal {font-size:11px;}"
    ".rx-app-weather .rx-wa-saved {padding:6px 8px;}",-1,NULL);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(p),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+2);
  g_object_unref(p);
}
static GtkWidget *rx_wa_reading(GtkWidget *parent,const char *ico,const char *title) {
  GtkWidget *row=box(0,8), *reading=rx_wa_label("—","rx-wa-reading",1);
  gtk_box_pack_start(GTK_BOX(row),rx_wa_icon(ico,14),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(row),rx_wa_label(title,NULL,0),TRUE,TRUE,0);
  gtk_box_pack_end(GTK_BOX(row),reading,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(parent),row,FALSE,FALSE,0);
  return reading;
}
static void rx_wa_clear(RxWeatherApp *a, const char *message) {
  rx_wa_set(a->place,a->city<0?"Météo":rx_wa_places[a->city].name);
  rx_wa_set(a->summary,message);
  rx_wa_set(a->subtitle,a->demo?"Démonstration · données fictives":
       a->live?"Prévisions à la demande · aucune position détectée":"Aucune donnée météo chargée");
  rx_wa_set(a->temp,"— °C"); rx_weather_icon_set(a->sky,-1,FALSE); rx_wa_set(a->feels,"Ressenti : —");
  for(int i=0;i<3;i++) rx_wa_set(a->metrics[i],"—");
  for(int i=0;i<4;i++) rx_wa_set(a->details[i],"—");
  for(int i=0;i<7;i++) {
    rx_wa_set(a->day_name[i],i==0?"Aujourd’hui":"—");
    rx_weather_icon_set(a->day_icon[i],-1,FALSE); rx_wa_set(a->day_temp[i],"— / —");
  }
  for(int i=0;i<6;i++) {
    rx_wa_set(a->hour_name[i],"—");
    rx_weather_icon_set(a->hour_icon[i],-1,FALSE); rx_wa_set(a->hour_temp[i],"—");
  }
}
static void rx_wa_value(GtkWidget *w,const char *n,const char *suffix) {
  if (!n || !*n || !strcmp(n,"-")) { rx_wa_set(w,"—"); return; }
  char *t=g_strdup_printf("%s%s",n,suffix); rx_wa_set(w,t); g_free(t);
}
static gboolean rx_wa_integer(const char *s,int low,int high,int *n) {
  if (!s || !*s) return FALSE;
  char *end=NULL;
  gint64 value=g_ascii_strtoll(s,&end,10);
  if (!end || end==s || *end || value<low || value>high) return FALSE;
  *n=(int)value;return TRUE;
}
static gboolean rx_wa_time(const char *s) {
  return s && strlen(s)==5 && g_ascii_isdigit(s[0]) && g_ascii_isdigit(s[1]) &&
      s[2]==':' && g_ascii_isdigit(s[3]) && g_ascii_isdigit(s[4]);
}
static gboolean rx_wa_render(RxWeatherApp *a,const char *data) {
  char **lines=g_strsplit(data?data:"","\n",-1);
  if(g_strv_length(lines)!=15) {g_strfreev(lines);return FALSE;}
  char **c=g_strsplit(lines[0],"\t",-1);
  if(g_strv_length(c)!=14 || !rx_wa_time(c[0])) {g_strfreev(c);g_strfreev(lines);return FALSE;}
  for(guint i=1;i<=13;i++) {char **d=g_strsplit(lines[i],"\t",-1);guint n=g_strv_length(d);g_strfreev(d);if(n!=4){g_strfreev(c);g_strfreev(lines);return FALSE;}}
  char *t;
  int code=-1,day=1,n;
  rx_wa_integer(c[3],0,99,&code);rx_wa_integer(c[4],0,1,&day);
  t=g_strdup_printf(a->demo?"Démonstration · données fictives · %s":"Heure locale du relevé : %s",c[0]);
  rx_wa_set(a->subtitle,t);g_free(t);
  rx_wa_value(a->temp,c[1]," °C");
  rx_weather_icon_set(a->sky,code,!day);
  rx_wa_set(a->summary,code>=0?rx_weather_desc(code):"Conditions indisponibles");
  t=g_strdup_printf("Ressenti : %s%s",!strcmp(c[2],"-")?"—":c[2],!strcmp(c[2],"-")?"":" °C");
  rx_wa_set(a->feels,t);g_free(t);
  rx_wa_value(a->metrics[0],c[5]," %");rx_wa_value(a->metrics[1],c[6]," km/h");rx_wa_value(a->metrics[2],c[8]," %");
  if (strcmp(c[6],"-") && rx_wa_integer(c[7],0,360,&n)) {
    static const char *directions[]={"N","NE","E","SE","S","SO","O","NO"};
    t=g_strdup_printf("%s km/h (%s)",c[6],directions[((n+22)/45)%8]);rx_wa_set(a->metrics[1],t);g_free(t);
  }
  rx_wa_value(a->details[0],c[9]," hPa");
  if(rx_wa_integer(c[10],0,100000,&n)) {
    t=g_strdup_printf(n<1000?"%d m":"%d km",n<1000?n:(n+500)/1000);rx_wa_set(a->details[1],t);g_free(t);
  }
  rx_wa_value(a->details[2],c[11],"");
  if(rx_wa_time(c[12]) && rx_wa_time(c[13])) {
    t=g_strdup_printf("%s / %s",c[12],c[13]);rx_wa_set(a->details[3],t);g_free(t);
  }
  for(int i=0;i<7;i++) {
    char **d=g_strsplit(lines[i+1],"\t",-1);int w;
    if(i>0 && rx_wa_integer(d[0],0,6,&w)) rx_wa_set(a->day_name[i],rx_wa_week[w]);
    if(rx_wa_integer(d[1],0,99,&w)) rx_weather_icon_set(a->day_icon[i],w,FALSE);
    if(strcmp(d[2],"-") && strcmp(d[3],"-")) {
      t=g_strdup_printf("%s° / %s°",d[2],d[3]);rx_wa_set(a->day_temp[i],t);g_free(t);
    }
    g_strfreev(d);
  }
  for(int i=0;i<6;i++) {
    char **d=g_strsplit(lines[i+8],"\t",-1);int w, bright=1;
    if(rx_wa_integer(d[0],0,23,&w)) {
      t=g_strdup_printf("%02d h",w);rx_wa_set(a->hour_name[i],t);g_free(t);
    }
    rx_wa_integer(d[2],0,1,&bright);
    if(rx_wa_integer(d[1],0,99,&w)) rx_weather_icon_set(a->hour_icon[i],w,!bright);
    rx_wa_value(a->hour_temp[i],d[3],"°C");g_strfreev(d);
  }
  g_strfreev(c);g_strfreev(lines);return TRUE;
}
static void rx_wa_demo(RxWeatherApp *a) {
  static const int temp[]={7,9,10,6,28,8,-2,26,5}, codes[]={2,61,2,3,2,61,71,0,3};
  int t=temp[a->city], c=codes[a->city];
  GString *s=g_string_new(NULL);
  g_string_append_printf(s,"20:52\t%d\t%d\t%d\t0\t82\t17\t225\t10\t1020\t10000\t0\t08:11\t16:56\n",t,t-2,c);
  int d[]={2,61,2,0,3,61,2};
  for(int i=0;i<7;i++) g_string_append_printf(s,"%d\t%d\t%d\t%d\n",(4+i)%7,d[i],t-5+(i%3),t+1+(i%3));
  for(int i=0;i<6;i++) g_string_append_printf(s,"%d\t%d\t0\t%d\n",(21+i)%24,i<2?c:3,t-(i+1)/2);
  (void)rx_wa_render(a,s->str);g_string_free(s,TRUE);
}
static void rx_wa_refresh_rail(RxWeatherApp *a);
static void rx_wa_select(GtkButton *b,gpointer data) {
  RxWeatherApp *a=data;
  if(a->process) return;
  a->city=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"weather-place"))-1;
  if(!a->demo) { char *key=g_strdup_printf("%d",a->city);pref_set("weather-app-city",key);g_free(key); }
  rx_wa_clear(a,a->live?"Actualise pour afficher les prévisions.":"Prévisions indisponibles");
  if(a->demo) rx_wa_demo(a);
  gtk_widget_set_sensitive(a->fetch,a->live && a->city>=0);
  rx_wa_refresh_rail(a);
}
static void rx_wa_refresh_rail(RxWeatherApp *a) {
  const char *query=gtk_entry_get_text(GTK_ENTRY(a->search));
  char *needle=g_utf8_casefold(query,-1);
  GList *children=gtk_container_get_children(GTK_CONTAINER(a->list));
  for(GList *p=children;p;p=p->next) gtk_widget_destroy(GTK_WIDGET(p->data));
  g_list_free(children);
  int count=0;
  for(guint i=0;i<G_N_ELEMENTS(rx_wa_places);i++) {
    if(!(a->saved & (1u<<i))) continue;
    char *name=g_utf8_casefold(rx_wa_places[i].name,-1);
    gboolean match=!*needle || strstr(name,needle);g_free(name);
    if(!match) continue;
    GtkWidget *b=gtk_button_new(),*row=box(0,7);
    rx_utility_class(b,"rx-wa-saved");
    if((int)i==a->city) rx_utility_class(b,"rx-util-accent");
    gtk_box_pack_start(GTK_BOX(row),rx_wa_icon("mark-location-symbolic",14),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(row),rx_wa_label(rx_wa_places[i].name,NULL,0),TRUE,TRUE,0);
    if(a->demo) {
      static const int temp[]={7,9,10,6,28,8,-2,26,5};
      char *s=g_strdup_printf("%d °C",temp[i]);gtk_box_pack_end(GTK_BOX(row),rx_wa_label(s,NULL,1),FALSE,FALSE,0);g_free(s);
    }
    gtk_container_add(GTK_CONTAINER(b),row);
    g_object_set_data(G_OBJECT(b),"weather-place",GINT_TO_POINTER(i+1));
    g_signal_connect(b,"clicked",G_CALLBACK(rx_wa_select),a);
    gtk_box_pack_start(GTK_BOX(a->list),b,FALSE,FALSE,0);
    count++;
  }
  if(!count) gtk_box_pack_start(GTK_BOX(a->list),rx_wa_label(*needle?"Aucun résultat":"Aucun lieu enregistré","rx-util-muted",0),FALSE,FALSE,4);
  g_free(needle);gtk_widget_show_all(a->list);gtk_widget_set_sensitive(a->list,!a->process);
}
static void rx_wa_search(GtkEditable *e,gpointer data) { (void)e;rx_wa_refresh_rail(data); }
static void rx_wa_add(GtkButton *b,gpointer data) {
  (void)b;RxWeatherApp *a=data;
  if(a->process) return;
  GtkWidget *d=gtk_dialog_new_with_buttons("Ajouter un lieu",GTK_WINDOW(a->owner),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
      "Annuler",GTK_RESPONSE_CANCEL,"Ajouter",GTK_RESPONSE_ACCEPT,NULL);
  GtkWidget *picker=gtk_combo_box_text_new();
  int first=-1;
  for(guint i=0;i<G_N_ELEMENTS(rx_wa_places);i++) if(!(a->saved & (1u<<i))) {
    char *id=g_strdup_printf("%u",i);
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(picker),id,rx_wa_places[i].name);g_free(id);
    if(first<0) first=(int)i;
  }
  GtkWidget *area=gtk_dialog_get_content_area(GTK_DIALOG(d));gtk_container_set_border_width(GTK_CONTAINER(area),16);
  if(first>=0) {
    gtk_combo_box_set_active(GTK_COMBO_BOX(picker),0);
    gtk_box_pack_start(GTK_BOX(area),picker,FALSE,FALSE,0);
  } else {
    gtk_widget_destroy(picker);picker=NULL;
    gtk_dialog_set_response_sensitive(GTK_DIALOG(d),GTK_RESPONSE_ACCEPT,FALSE);
    gtk_box_pack_start(GTK_BOX(area),rx_wa_label("Tous les lieux du catalogue local sont enregistrés.",NULL,0),FALSE,FALSE,0);
  }
  gtk_widget_show_all(d);
  if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_ACCEPT && picker) {
    const char *id=gtk_combo_box_get_active_id(GTK_COMBO_BOX(picker));int n;
    if(rx_wa_integer(id,0,G_N_ELEMENTS(rx_wa_places)-1,&n)) {
      a->city=n;a->saved|=1u<<n;
      if(!a->demo) {
        char *v=g_strdup_printf("%u",a->saved);pref_set("weather-app-places",v);g_free(v);
        v=g_strdup_printf("%d",n);pref_set("weather-app-city",v);g_free(v);
      }
      gtk_entry_set_text(GTK_ENTRY(a->search),"");
      rx_wa_refresh_rail(a);rx_wa_clear(a,a->live?"Actualise pour afficher les prévisions.":"Prévisions indisponibles");
      if(a->demo) rx_wa_demo(a);
      gtk_widget_set_sensitive(a->fetch,a->live);
    }
  }
  gtk_widget_destroy(d);
}
static void rx_wa_settings(GtkButton *b,gpointer data) {
  (void)b;RxWeatherApp *a=data;
  GtkWidget *d=gtk_dialog_new_with_buttons("Paramètres météo",GTK_WINDOW(a->owner),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
    "Fermer",GTK_RESPONSE_CLOSE,NULL);
  GtkWidget *area=gtk_dialog_get_content_area(GTK_DIALOG(d));
  gtk_container_set_border_width(GTK_CONTAINER(area),16);
  GtkWidget *copy=gtk_label_new(a->demo?"La démonstration utilise uniquement des données fictives.":a->live?
      "En choisissant Actualiser, seules les coordonnées du centre-ville sont envoyées à Open-Meteo. Aucun accès à ta position ni actualisation en arrière-plan.":
      "Actualisation en ligne non configurée. Les lieux enregistrés restent sur cet ordinateur ; aucune géolocalisation n’est utilisée.");
  gtk_label_set_line_wrap(GTK_LABEL(copy),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(copy),53);gtk_label_set_xalign(GTK_LABEL(copy),0);
  gtk_box_pack_start(GTK_BOX(area),copy,FALSE,FALSE,0);
  if(a->live) gtk_box_pack_start(GTK_BOX(area),gtk_link_button_new_with_label("https://open-meteo.com/en/license","Open-Meteo · CC BY 4.0 · valeurs arrondies"),FALSE,FALSE,4);
  gtk_widget_show_all(d);gtk_dialog_run(GTK_DIALOG(d));gtk_widget_destroy(d);
}
static gboolean rx_wa_timeout(gpointer data) {
  RxWeatherApp *a=data;a->timeout=0;if(a->process)g_subprocess_force_exit(a->process);return G_SOURCE_REMOVE;
}
static void rx_wa_done(GObject *source,GAsyncResult *r,gpointer data) {
  GWeakRef *ref=data;GObject *owner=g_weak_ref_get(ref);g_weak_ref_clear(ref);g_free(ref);
  char *out=NULL;GError *error=NULL;
  gboolean ok=g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source),r,&out,NULL,&error);
  if(owner) {
    RxWeatherApp *a=g_object_get_data(owner,"rx-weather-app");
    if(a && a->process==G_SUBPROCESS(source)) {
      if(a->timeout)g_source_remove(a->timeout);
      a->timeout=0;g_clear_object(&a->process);
      gtk_widget_set_sensitive(a->list,TRUE);gtk_widget_set_sensitive(a->fetch,TRUE);
      if(!ok || !g_subprocess_get_successful(G_SUBPROCESS(source)) || !rx_wa_render(a,out))
        rx_wa_clear(a,"Météo indisponible · réessaie.");
    }
    g_object_unref(owner);
  }
  g_free(out);g_clear_error(&error);
}
static void rx_wa_fetch(GtkButton *b,gpointer data) {
  (void)b;RxWeatherApp *a=data;
  if(!a->live || a->city<0 || a->process) return;
  rx_wa_clear(a,"Actualisation…");
  GError *error=NULL;
  const RxWeatherCity *city=&rx_wa_places[a->city];
  a->process=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,&error,
    "/usr/bin/python3","-I","-c",rx_wa_python,city->lat,city->lon,NULL);
  if(!a->process) {g_clear_error(&error);rx_wa_clear(a,"Météo indisponible");return;}
  gtk_widget_set_sensitive(a->list,FALSE);gtk_widget_set_sensitive(a->fetch,FALSE);
  GWeakRef *ref=g_new0(GWeakRef,1);g_weak_ref_init(ref,G_OBJECT(a->owner));
  a->timeout=g_timeout_add_seconds(8,rx_wa_timeout,a);
  g_subprocess_communicate_utf8_async(a->process,NULL,NULL,rx_wa_done,ref);
}
static void rx_wa_free(gpointer data) {
  RxWeatherApp *a=data;
  if(a->timeout)g_source_remove(a->timeout);
  if(a->process)g_subprocess_force_exit(a->process);
  g_clear_object(&a->process);g_free(a);
}
static void rx_wa_destroy(GtkWidget *w,gpointer unused) {
  (void)unused;
  RxWeatherApp *a=g_object_get_data(G_OBJECT(w),"rx-weather-app");
  if(a && a->search) g_signal_handlers_disconnect_by_data(a->search,a);
  g_object_set_data(G_OBJECT(w),"rx-weather-app",NULL);
}
static void rx_app_weather(void) {
  app_window("Météo",1162,696);
  rx_utility_style(window);rx_weather_style();rx_wa_style();rx_utility_class(window,"rx-app-weather");
  RxWeatherApp *a=g_new0(RxWeatherApp,1);a->owner=window;a->city=-1;
  a->demo=rx_test_demo();
  a->live=!a->demo && !g_strcmp0(g_getenv("RUXEN_WEATHER_ENABLED"),"1");
  if(a->demo){a->saved=15;a->city=0;}
  else {
    char *s=pref_string("weather-app-places","0");int mask;
    if(rx_wa_integer(s,0,(1u<<G_N_ELEMENTS(rx_wa_places))-1,&mask))a->saved=(guint)mask;
    g_free(s);s=pref_string("weather-app-city","-1");int city;
    if(rx_wa_integer(s,0,G_N_ELEMENTS(rx_wa_places)-1,&city) && (a->saved&(1u<<city)))a->city=city;
    g_free(s);
  }
  g_object_set_data_full(G_OBJECT(window),"rx-weather-app",a,rx_wa_free);
  g_signal_connect(window,"destroy",G_CALLBACK(rx_wa_destroy),NULL);
  GtkWidget *base=box(0,0),*rail=box(1,11),*content=box(1,14);
  rx_utility_class(rail,"rx-util-rail");rx_utility_class(content,"rx-util-content");
  gtk_container_set_border_width(GTK_CONTAINER(rail),14);gtk_widget_set_size_request(rail,266,-1);gtk_widget_set_hexpand(rail,FALSE);
  gtk_container_set_border_width(GTK_CONTAINER(content),16);
  a->search=gtk_search_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(a->search),"Rechercher une ville…");
  gtk_entry_set_width_chars(GTK_ENTRY(a->search),14);
  gtk_box_pack_start(GTK_BOX(rail),a->search,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(rail),rx_wa_label("Mes lieux","rx-util-muted",0),FALSE,FALSE,0);
  a->list=box(1,4);gtk_box_pack_start(GTK_BOX(rail),a->list,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(rail),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  GtkWidget *add=button("+  Ajouter un lieu",NULL), *settings=button("Paramètres",NULL);
  g_signal_connect(add,"clicked",G_CALLBACK(rx_wa_add),a);g_signal_connect(settings,"clicked",G_CALLBACK(rx_wa_settings),a);
  gtk_box_pack_start(GTK_BOX(rail),add,FALSE,FALSE,0);gtk_box_pack_end(GTK_BOX(rail),settings,FALSE,FALSE,0);
  g_signal_connect(a->search,"changed",G_CALLBACK(rx_wa_search),a);
  gtk_box_pack_start(GTK_BOX(base),rail,FALSE,FALSE,0);

  GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_AUTOMATIC,GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll),content);gtk_box_pack_start(GTK_BOX(base),scroll,TRUE,TRUE,0);
  GtkWidget *heading=box(0,8),*head=box(1,4),*cityline=box(0,8);
  gtk_box_pack_start(GTK_BOX(cityline),rx_wa_icon("mark-location-symbolic",19),FALSE,FALSE,0);
  a->place=rx_wa_label("Météo","rx-wa-place",0);gtk_box_pack_start(GTK_BOX(cityline),a->place,TRUE,TRUE,0);
  a->subtitle=rx_wa_label("","rx-util-muted",0);gtk_box_pack_start(GTK_BOX(head),cityline,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(head),a->subtitle,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(heading),head,TRUE,TRUE,0);
  a->fetch=button("Actualiser",NULL);gtk_widget_set_sensitive(a->fetch,a->live && a->city>=0);
  gtk_widget_set_tooltip_text(a->fetch,"Envoie seulement les coordonnées du centre-ville à Open-Meteo.");
  g_signal_connect(a->fetch,"clicked",G_CALLBACK(rx_wa_fetch),a);
  if(a->live) gtk_box_pack_end(GTK_BOX(heading),a->fetch,FALSE,FALSE,0);
  else { g_object_ref_sink(a->fetch); g_object_set_data_full(G_OBJECT(window),"rx-weather-disabled-fetch",a->fetch,g_object_unref); }
  gtk_box_pack_start(GTK_BOX(content),heading,FALSE,FALSE,0);

  GtkWidget *hero=box(0,18),*present=box(0,15),*values=box(1,3),*metrics=box(1,10);
  gtk_widget_set_valign(metrics,GTK_ALIGN_CENTER);
  a->sky=rx_weather_icon(92);gtk_box_pack_start(GTK_BOX(present),a->sky,FALSE,FALSE,0);
  a->temp=rx_wa_label("— °C","rx-wa-temp",0);a->summary=rx_wa_label("","rx-wa-section",0);a->feels=rx_wa_label("","rx-util-muted",0);
  gtk_box_pack_start(GTK_BOX(values),a->temp,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(values),a->summary,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(values),a->feels,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(present),values,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(hero),present,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(hero),gtk_separator_new(GTK_ORIENTATION_VERTICAL),FALSE,FALSE,0);
  a->metrics[0]=rx_wa_reading(metrics,"weather-showers-symbolic","Humidité");
  a->metrics[1]=rx_wa_reading(metrics,"weather-windy-symbolic","Vent");
  a->metrics[2]=rx_wa_reading(metrics,"weather-showers-scattered-symbolic","Précipitations");
  gtk_box_pack_start(GTK_BOX(hero),metrics,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(content),hero,FALSE,FALSE,5);
  GtkWidget *days=box(0,6);gtk_box_set_homogeneous(GTK_BOX(days),TRUE);
  for(int i=0;i<7;i++) {
    GtkWidget *tile=box(1,5);
    rx_utility_class(tile,"rx-util-panel");rx_utility_class(tile,"rx-wa-tile");
    if(!i)rx_utility_class(tile,"rx-wa-today");
    gtk_box_pack_start(GTK_BOX(tile),a->day_name[i]=rx_wa_label("—","rx-wa-reading",.5),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(tile),a->day_icon[i]=rx_weather_icon(30),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(tile),a->day_temp[i]=rx_wa_label("—",NULL,.5),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(days),tile,TRUE,TRUE,0);
  }
  gtk_box_pack_start(GTK_BOX(content),days,FALSE,FALSE,0);

  GtkWidget *lower=box(0,10),*hourly=box(1,10),*extra=box(1,10);
  rx_utility_class(hourly,"rx-util-panel");rx_utility_class(extra,"rx-util-panel");
  gtk_container_set_border_width(GTK_CONTAINER(hourly),12);gtk_container_set_border_width(GTK_CONTAINER(extra),12);
  gtk_box_pack_start(GTK_BOX(hourly),rx_wa_label("Prévisions horaires","rx-wa-section",0),FALSE,FALSE,0);
  GtkWidget *hours=box(0,4);gtk_box_set_homogeneous(GTK_BOX(hours),TRUE);
  for(int i=0;i<6;i++) {
    GtkWidget *col=box(1,6);
    gtk_box_pack_start(GTK_BOX(col),a->hour_name[i]=rx_wa_label("—","rx-util-muted",.5),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(col),a->hour_icon[i]=rx_weather_icon(25),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(col),a->hour_temp[i]=rx_wa_label("—",NULL,.5),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(hours),col,TRUE,TRUE,0);
  }
  gtk_box_pack_start(GTK_BOX(hourly),hours,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(extra),rx_wa_label("Autres données","rx-wa-section",0),FALSE,FALSE,0);
  a->details[0]=rx_wa_reading(extra,"speedometer-symbolic","Pression");
  a->details[1]=rx_wa_reading(extra,"view-reveal-symbolic","Visibilité");
  a->details[2]=rx_wa_reading(extra,"weather-clear-symbolic","Indice UV");
  a->details[3]=rx_wa_reading(extra,"weather-few-clouds-symbolic","Lever / coucher du soleil");
  gtk_box_pack_start(GTK_BOX(lower),hourly,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(lower),extra,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(content),lower,FALSE,FALSE,0);
  if(a->live) {
    GtkWidget *credit=gtk_link_button_new_with_label("https://open-meteo.com/en/license","Open-Meteo · CC BY 4.0 · données arrondies");
    gtk_widget_set_halign(credit,GTK_ALIGN_START);rx_utility_class(credit,"rx-wa-legal");
    gtk_box_pack_start(GTK_BOX(content),credit,FALSE,FALSE,0);
  }
  gtk_container_add(GTK_CONTAINER(window),base);
  rx_wa_refresh_rail(a);
  rx_wa_clear(a,a->city<0?"Ajoute un lieu pour commencer.":a->live?"Actualise pour afficher les prévisions.":"Prévisions indisponibles");
  if(a->demo) rx_wa_demo(a);
}
#endif

