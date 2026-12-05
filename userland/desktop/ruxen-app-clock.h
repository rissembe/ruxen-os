#ifndef RUXEN_APP_CLOCK_H
#define RUXEN_APP_CLOCK_H

typedef enum { RXC_ONCE, RXC_DAILY, RXC_WORKDAYS, RXC_WEEKEND } RxClockRepeat;
typedef struct { int hour,min,last; RxClockRepeat repeat; gboolean active; char *title; } RxClockAlarm;
typedef struct {
  GtkWidget *owner,*stack,*nav[4],*local,*date,*alarm_rows,*alarm_hint;
  GtkWidget *world_time[3],*world_detail[3];
  GTimeZone *zones[3];
  GtkWidget *timer_read,*timer_button,*timer_h,*timer_m,*timer_s;
  GtkWidget *chrono_read,*chrono_button,*lap_button,*laps;
  gint64 timer_end,timer_left,chrono_started,chrono_elapsed,last_lap,wall_second;
  guint refresh,lap_count;
  GPtrArray *alarms;
} RxClockApp;
static const char *const rxc_repeat[]={"Une fois","Tous les jours","En semaine (lun. à ven.)","Samedi et dimanche"};
static const char *const rxc_restricted_note="Les alertes fonctionnent tant que Horloge reste ouverte et que la session est active.";
static GtkWidget *rxc_text(const char *text,const char *style) {
  GtkWidget *l=label(text,style);
  gtk_label_set_xalign(GTK_LABEL(l),0);
  gtk_label_set_ellipsize(GTK_LABEL(l),PANGO_ELLIPSIZE_END);
  return l;
}
static void rxc_hint(GtkWidget *l,const char *text) {
  gtk_label_set_ellipsize(GTK_LABEL(l),PANGO_ELLIPSIZE_NONE);
  gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);
  gtk_label_set_max_width_chars(GTK_LABEL(l),37);
  gtk_label_set_text(GTK_LABEL(l),text);
}
static GtkWidget *rxc_button(const char *title,const char *style) {
  GtkWidget *b=gtk_button_new_with_label(title);
  if(style)rx_utility_class(b,style);
  return b;
}
static GtkWidget *rxc_icon_button(const char *icon,const char *title) {
  GtkWidget *b=gtk_button_new_from_icon_name(icon,GTK_ICON_SIZE_MENU);
  gtk_button_set_relief(GTK_BUTTON(b),GTK_RELIEF_NONE);
  atk_object_set_name(gtk_widget_get_accessible(b),title);
  gtk_widget_set_tooltip_text(b,title);
  return b;
}
static void rxc_free_alarm(gpointer data) {
  RxClockAlarm *a=data;g_free(a->title);g_free(a);
}
static gchar *rxc_alarm_path(void) {
  return g_build_filename(g_get_user_config_dir(),"ruxen","clock.ini",NULL);
}
static void rxc_load(RxClockApp *c) {
  GKeyFile *key=g_key_file_new();
  char *path=rxc_alarm_path();
  if (g_key_file_load_from_file(key,path,G_KEY_FILE_NONE,NULL)) {
    gsize n;
    char **groups=g_key_file_get_groups(key,&n);
    for (gsize i=0;i<n&&c->alarms->len<64;i++) {
      if (!g_str_has_prefix(groups[i],"Alarme ")) continue;
      RxClockAlarm *a=g_new0(RxClockAlarm,1);
      GError *error=NULL;
      a->hour=g_key_file_get_integer(key,groups[i],"Heure",&error);
      if (error) {g_clear_error(&error);g_free(a);continue;}
      a->min=g_key_file_get_integer(key,groups[i],"Minute",&error);
      if (error || a->hour<0 || a->hour>23 || a->min<0 || a->min>59) {
        g_clear_error(&error);g_free(a);continue;
      }
      a->repeat=CLAMP(g_key_file_get_integer(key,groups[i],"Répétition",NULL),RXC_ONCE,RXC_WEEKEND);
      a->last=g_key_file_get_integer(key,groups[i],"Dernière sonnerie",NULL);
      a->active=g_key_file_get_boolean(key,groups[i],"Active",NULL);
      a->title=g_key_file_get_string(key,groups[i],"Titre",NULL);
      g_ptr_array_add(c->alarms,a);
    }
    g_strfreev(groups);
  }
  g_free(path);g_key_file_unref(key);
}
static void rxc_save(RxClockApp *c) {
  GKeyFile *key=g_key_file_new();
  for (guint i=0;i<c->alarms->len;i++) {
    RxClockAlarm *a=g_ptr_array_index(c->alarms,i);
    char *section=g_strdup_printf("Alarme %u",i+1);
    g_key_file_set_integer(key,section,"Heure",a->hour);
    g_key_file_set_integer(key,section,"Minute",a->min);
    g_key_file_set_integer(key,section,"Répétition",a->repeat);
    g_key_file_set_integer(key,section,"Dernière sonnerie",a->last);
    g_key_file_set_boolean(key,section,"Active",a->active);
    g_key_file_set_string(key,section,"Titre",a->title?a->title:"");
    g_free(section);
  }
  char *path=rxc_alarm_path(),*dir=g_path_get_dirname(path);
  GError *error=NULL;
  gsize length;
  char *contents=g_key_file_to_data(key,&length,NULL);
  gboolean ok=g_mkdir_with_parents(dir,0700)==0 && g_file_set_contents(path,contents,length,&error);
  if (c->alarm_hint) rxc_hint(c->alarm_hint,ok?rxc_restricted_note:
      "Impossible d’enregistrer les alarmes. Les changements ne sont conservés que pour cette session.");
  g_clear_error(&error);g_free(contents);g_free(path);g_free(dir);g_key_file_unref(key);
}
static void rxc_notice_close(GtkDialog *dialog,int response,gpointer owner) {
  (void)response;
  gtk_window_set_urgency_hint(GTK_WINDOW(owner),FALSE);
  gtk_widget_destroy(GTK_WIDGET(dialog));
}
static void rxc_alert(RxClockApp *c,const char *title,const char *text) {
  gdk_display_beep(gtk_widget_get_display(c->owner));
  GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(c->owner),GTK_DIALOG_DESTROY_WITH_PARENT,
      GTK_MESSAGE_INFO,GTK_BUTTONS_OK,"%s",title);
  if (text) gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),"%s",text);
  rx_utility_style(dialog);
  g_signal_connect(dialog,"response",G_CALLBACK(rxc_notice_close),c->owner);
  gtk_window_set_urgency_hint(GTK_WINDOW(c->owner),TRUE);
  gtk_widget_show(dialog);
}
static void rxc_clear(GtkWidget *parent) {
  GList *children=gtk_container_get_children(GTK_CONTAINER(parent));
  for (GList *p=children;p;p=p->next) gtk_widget_destroy(p->data);
  g_list_free(children);
}
static void rxc_alarms_render(RxClockApp *c);
static GtkWidget *rxc_spin(int lower,int upper,int value,const char *name) {
  GtkWidget *spin=gtk_spin_button_new_with_range(lower,upper,1);
  gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(spin),TRUE);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin),value);
  atk_object_set_name(gtk_widget_get_accessible(spin),name);
  return spin;
}
static void rxc_alarm_dialog(RxClockApp *c,RxClockAlarm *alarm) {
  GtkWidget *dialog=gtk_dialog_new_with_buttons(alarm?"Modifier l’alarme":"Nouvelle alarme",
      GTK_WINDOW(c->owner),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
      "Annuler",GTK_RESPONSE_CANCEL,"Enregistrer",GTK_RESPONSE_ACCEPT,NULL);
  rx_utility_style(dialog);
  GtkWidget *body=gtk_dialog_get_content_area(GTK_DIALOG(dialog));
  GtkWidget *fields=box(1,8),*time=box(0,6);
  gtk_container_set_border_width(GTK_CONTAINER(fields),16);
  GtkWidget *h=rxc_spin(0,23,alarm?alarm->hour:7,"Heures"),*m=rxc_spin(0,59,alarm?alarm->min:0,"Minutes");
  GtkWidget *title=gtk_entry_new(),*repeat=gtk_combo_box_text_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(title),"Nom facultatif");
  gtk_entry_set_max_length(GTK_ENTRY(title),72);
  if (alarm&&alarm->title) gtk_entry_set_text(GTK_ENTRY(title),alarm->title);
  for (guint i=0;i<G_N_ELEMENTS(rxc_repeat);i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(repeat),rxc_repeat[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(repeat),alarm?alarm->repeat:RXC_ONCE);
  gtk_box_pack_start(GTK_BOX(time),h,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(time),rxc_text(":",NULL),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(time),m,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(fields),time,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(fields),title,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(fields),repeat,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(body),fields,TRUE,TRUE,0);
  GtkWidget *remove=alarm?gtk_dialog_add_button(GTK_DIALOG(dialog),"Supprimer",GTK_RESPONSE_REJECT):NULL;
  if (remove) rx_utility_class(remove,"destructive-action");
  gtk_dialog_set_default_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
  gtk_widget_show_all(body);
  int result=gtk_dialog_run(GTK_DIALOG(dialog));
  if (result==GTK_RESPONSE_ACCEPT) {
    if (!alarm && c->alarms->len<64) {
      alarm=g_new0(RxClockAlarm,1);alarm->active=TRUE;g_ptr_array_add(c->alarms,alarm);
    }
    if (alarm) {
      alarm->hour=gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(h));
      alarm->min=gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(m));
      alarm->repeat=gtk_combo_box_get_active(GTK_COMBO_BOX(repeat));
      alarm->last=0;
      g_free(alarm->title);alarm->title=g_strdup(gtk_entry_get_text(GTK_ENTRY(title)));
    }
  } else if (result==GTK_RESPONSE_REJECT && alarm) g_ptr_array_remove(c->alarms,alarm);
  gtk_widget_destroy(dialog);
  if (result==GTK_RESPONSE_ACCEPT || result==GTK_RESPONSE_REJECT) {rxc_save(c);rxc_alarms_render(c);}
}
static void rxc_alarm_add(GtkButton *w,gpointer user) {
  (void)w;rxc_alarm_dialog(user,NULL);
}
static void rxc_alarm_edit(GtkButton *w,gpointer user) {
  RxClockAlarm *a=g_object_get_data(G_OBJECT(w),"rxc-alarm");
  rxc_alarm_dialog(user,a);
}
static void rxc_alarm_switch(GObject *w,GParamSpec *prop,gpointer user) {
  (void)prop;
  RxClockAlarm *alarm=g_object_get_data(w,"rxc-alarm");
  alarm->active=gtk_switch_get_active(GTK_SWITCH(w));
  rxc_save(user);
}
static void rxc_alarms_render(RxClockApp *c) {
  rxc_clear(c->alarm_rows);
  if (!c->alarms->len) {
    GtkWidget *empty=box(1,7);
    rx_utility_class(empty,"rx-util-panel");
    gtk_box_pack_start(GTK_BOX(empty),rxc_text("Aucune alarme","rx-clock-alarm-time"),FALSE,FALSE,0);
    GtkWidget *hint=rxc_text("","rx-util-muted");
    rxc_hint(hint,"Ajoutez une alarme pour recevoir un rappel à l’heure de votre choix.");
    gtk_box_pack_start(GTK_BOX(empty),hint,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(c->alarm_rows),empty,FALSE,FALSE,0);
  }
  for (guint i=0;i<c->alarms->len;i++) {
    RxClockAlarm *a=g_ptr_array_index(c->alarms,i);
    GtkWidget *row=box(0,10),*left=box(1,3);
    rx_utility_class(row,"rx-util-panel");
    char *time=g_strdup_printf("%02d:%02d",a->hour,a->min);
    GtkWidget *mark=rxc_text(time,"rx-clock-alarm-time");g_free(time);
    char *name=a->title&&*a->title?g_strdup_printf("%s · %s",a->title,rxc_repeat[a->repeat]):g_strdup(rxc_repeat[a->repeat]);
    GtkWidget *repeat=rxc_text(name,"rx-util-muted");g_free(name);
    gtk_box_pack_start(GTK_BOX(left),mark,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(left),repeat,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(row),left,TRUE,TRUE,0);
    GtkWidget *toggle=gtk_switch_new(),*edit=rxc_icon_button("view-more-symbolic","Modifier ou supprimer cette alarme");
    gtk_switch_set_active(GTK_SWITCH(toggle),a->active);
    atk_object_set_name(gtk_widget_get_accessible(toggle),"Activer cette alarme");
    g_object_set_data(G_OBJECT(toggle),"rxc-alarm",a);
    g_object_set_data(G_OBJECT(edit),"rxc-alarm",a);
    g_signal_connect(toggle,"notify::active",G_CALLBACK(rxc_alarm_switch),c);
    g_signal_connect(edit,"clicked",G_CALLBACK(rxc_alarm_edit),c);
    gtk_widget_set_valign(toggle,GTK_ALIGN_CENTER);
    gtk_widget_set_valign(edit,GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(row),toggle,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(row),edit,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(c->alarm_rows),row,FALSE,FALSE,0);
  }
  gtk_widget_show_all(c->alarm_rows);
}
static char *rxc_duration(gint64 usec,gboolean detail) {
  gint64 whole=detail?usec/G_USEC_PER_SEC:(usec+G_USEC_PER_SEC-1)/G_USEC_PER_SEC;
  if (detail) return g_strdup_printf("%02" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT ".%02" G_GINT64_FORMAT,
      whole/3600,(whole/60)%60,whole%60,(usec/10000)%100);
  return g_strdup_printf("%02" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,whole/3600,(whole/60)%60,whole%60);
}
static void rxc_show_duration(GtkWidget *w,gint64 value,gboolean detail) {
  char *t=rxc_duration(MAX(value,0),detail);
  if (g_strcmp0(gtk_label_get_text(GTK_LABEL(w)),t)) gtk_label_set_text(GTK_LABEL(w),t);
  g_free(t);
}
static gint64 rxc_timer_input(RxClockApp *c) {
  return G_USEC_PER_SEC*(gint64)(3600*gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(c->timer_h))+
      60*gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(c->timer_m))+
      gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(c->timer_s)));
}
static void rxc_timer_editable(RxClockApp *c,gboolean value) {
  gtk_widget_set_sensitive(c->timer_h,value);
  gtk_widget_set_sensitive(c->timer_m,value);
  gtk_widget_set_sensitive(c->timer_s,value);
}
static void rxc_timer_input_changed(GtkSpinButton *w,gpointer user) {
  (void)w;RxClockApp *c=user;
  if (!c->timer_end&&!c->timer_left) {
    gint64 value=rxc_timer_input(c);
    rxc_show_duration(c->timer_read,value,FALSE);
    gtk_widget_set_sensitive(c->timer_button,value>0);
  }
}
static void rxc_timer_toggle(GtkButton *w,gpointer user) {
  (void)w;RxClockApp *c=user;
  gint64 now=g_get_monotonic_time();
  if (c->timer_end) {
    c->timer_left=MAX(c->timer_end-now,1);
    c->timer_end=0;
    gtk_button_set_label(GTK_BUTTON(c->timer_button),"Reprendre");
  } else {
    gint64 duration=c->timer_left?c->timer_left:rxc_timer_input(c);
    if (!duration) return;
    c->timer_end=now+duration;c->timer_left=0;
    rxc_timer_editable(c,FALSE);
    gtk_button_set_label(GTK_BUTTON(c->timer_button),"Pause");
  }
}
static void rxc_timer_reset(GtkButton *w,gpointer user) {
  (void)w;RxClockApp *c=user;
  c->timer_end=c->timer_left=0;
  rxc_timer_editable(c,TRUE);
  gtk_button_set_label(GTK_BUTTON(c->timer_button),"Démarrer");
  rxc_timer_input_changed(NULL,c);
}
static gint64 rxc_chrono_value(RxClockApp *c,gint64 now) {
  return c->chrono_elapsed+(c->chrono_started?now-c->chrono_started:0);
}
static void rxc_chrono_toggle(GtkButton *w,gpointer user) {
  (void)w;RxClockApp *c=user;
  gint64 now=g_get_monotonic_time();
  if (c->chrono_started) {
    c->chrono_elapsed=rxc_chrono_value(c,now);c->chrono_started=0;
    gtk_button_set_label(GTK_BUTTON(c->chrono_button),"Reprendre");
  } else {
    c->chrono_started=now;
    gtk_button_set_label(GTK_BUTTON(c->chrono_button),"Pause");
  }
  gtk_widget_set_sensitive(c->lap_button,c->chrono_started!=0);
}
static void rxc_chrono_reset(GtkButton *w,gpointer user) {
  (void)w;RxClockApp *c=user;
  c->chrono_elapsed=c->chrono_started=c->last_lap=0;c->lap_count=0;
  rxc_clear(c->laps);
  rxc_show_duration(c->chrono_read,0,TRUE);
  gtk_button_set_label(GTK_BUTTON(c->chrono_button),"Démarrer");
  gtk_widget_set_sensitive(c->lap_button,FALSE);
}
static void rxc_chrono_lap(GtkButton *w,gpointer user) {
  (void)w;RxClockApp *c=user;
  if (!c->chrono_started) return;
  gint64 value=rxc_chrono_value(c,g_get_monotonic_time());
  char *split=rxc_duration(value-c->last_lap,TRUE),*total=rxc_duration(value,TRUE);
  char *name=g_strdup_printf("Tour %u",++c->lap_count),*detail=g_strdup_printf("+%s   ·   %s",split,total);
  c->last_lap=value;GtkWidget *row=box(0,8);
  gtk_box_pack_start(GTK_BOX(row),rxc_text(name,NULL),TRUE,TRUE,0);
  gtk_box_pack_end(GTK_BOX(row),rxc_text(detail,"rx-util-muted"),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(c->laps),row,FALSE,FALSE,0);
  gtk_box_reorder_child(GTK_BOX(c->laps),row,0);
  gtk_widget_show_all(row);
  g_free(split);g_free(total);g_free(name);g_free(detail);
}
static void rxc_wall_tick(RxClockApp *c) {
  GDateTime *now=g_date_time_new_now_local();
  char *time=g_date_time_format(now,"%H:%M:%S"),*date=g_date_time_format(now,"%d / %m / %Y");
  gtk_label_set_text(GTK_LABEL(c->local),time);gtk_label_set_text(GTK_LABEL(c->date),date);
  g_free(time);g_free(date);
  int day=g_date_time_get_day_of_month(now),month=g_date_time_get_month(now),year=g_date_time_get_year(now);
  int today=year*10000+month*100+day;
  for (guint i=0;i<G_N_ELEMENTS(c->zones);i++) {
    if (!c->zones[i]) continue;
    GDateTime *zone=g_date_time_to_timezone(now,c->zones[i]);
    char *display=g_date_time_format(zone,"%H:%M");
    int seconds=(int)(g_date_time_get_utc_offset(zone)/G_USEC_PER_SEC);
    char *offset=seconds%3600?g_strdup_printf("UTC%s%d:%02d",seconds<0?"−":"+",ABS(seconds)/3600,(ABS(seconds)/60)%60):
                               g_strdup_printf("UTC%s%d",seconds<0?"−":"+",ABS(seconds)/3600);
    char *sub=g_date_time_get_day_of_month(zone)!=day?
        g_strdup_printf("%s · %02d/%02d",offset,g_date_time_get_day_of_month(zone),g_date_time_get_month(zone)):g_strdup(offset);
    gtk_label_set_text(GTK_LABEL(c->world_time[i]),display);
    gtk_label_set_text(GTK_LABEL(c->world_detail[i]),sub);
    g_free(display);g_free(offset);g_free(sub);g_date_time_unref(zone);
  }
  gboolean dirty=FALSE;
  int weekday=g_date_time_get_day_of_week(now),hour=g_date_time_get_hour(now),minute=g_date_time_get_minute(now);
  for (guint i=0;i<c->alarms->len;i++) {
    RxClockAlarm *a=g_ptr_array_index(c->alarms,i);
    if (!a->active || a->last==today || a->hour!=hour || a->min!=minute ||
        (a->repeat==RXC_WORKDAYS&&weekday>5) || (a->repeat==RXC_WEEKEND&&weekday<=5)) continue;
    a->last=today;
    if (a->repeat==RXC_ONCE) a->active=FALSE;
    char *t=g_strdup_printf("%02d:%02d",hour,minute);
    rxc_alert(c,a->title&&*a->title?a->title:"Alarme",t);
    g_free(t);dirty=TRUE;
  }
  if (dirty) {rxc_save(c);rxc_alarms_render(c);}
  g_date_time_unref(now);
}
static gboolean rxc_refresh(gpointer user) {
  RxClockApp *c=user;
  gint64 now=g_get_monotonic_time(),second=g_get_real_time()/G_USEC_PER_SEC;
  if (second!=c->wall_second) {c->wall_second=second;rxc_wall_tick(c);}
  if (c->timer_end) {
    if (now>=c->timer_end) {
      c->timer_end=c->timer_left=0;
      rxc_timer_editable(c,TRUE);
      gtk_button_set_label(GTK_BUTTON(c->timer_button),"Démarrer");
      rxc_show_duration(c->timer_read,0,FALSE);
      rxc_alert(c,"Minuteur terminé","Le temps défini est écoulé.");
    } else rxc_show_duration(c->timer_read,c->timer_end-now,FALSE);
  }
  if (c->chrono_started) rxc_show_duration(c->chrono_read,rxc_chrono_value(c,now),TRUE);
  return G_SOURCE_CONTINUE;
}
static void rxc_free(gpointer data) {
  RxClockApp *c=data;
  if (c->refresh) g_source_remove(c->refresh);
  for (guint i=0;i<G_N_ELEMENTS(c->zones);i++) if(c->zones[i])g_time_zone_unref(c->zones[i]);
  g_ptr_array_unref(c->alarms);g_free(c);
}
static GtkWidget *rxc_local_page(RxClockApp *c) {
  GtkWidget *page=box(1,14),*panel=box(1,6);
  rx_utility_class(panel,"rx-util-panel");
  gtk_box_pack_start(GTK_BOX(page),rxc_text("Horloge","rx-util-title"),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(panel),rxc_text("Heure locale","rx-util-muted"),FALSE,FALSE,0);
  c->local=rxc_text("","rx-clock-time");
  c->date=rxc_text("","rx-util-muted");
  gtk_box_pack_start(GTK_BOX(panel),c->local,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(panel),c->date,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(page),panel,FALSE,FALSE,0);
  return page;
}
static GtkWidget *rxc_alarms_page(RxClockApp *c) {
  GtkWidget *page=box(1,12),*bar=box(0,10);
  gtk_box_pack_start(GTK_BOX(bar),rxc_text("Alarmes","rx-util-title"),TRUE,TRUE,0);
  GtkWidget *add=rxc_button("＋  Nouvelle alarme","rx-util-accent");
  g_signal_connect(add,"clicked",G_CALLBACK(rxc_alarm_add),c);
  gtk_box_pack_end(GTK_BOX(bar),add,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(page),bar,FALSE,FALSE,0);
  c->alarm_hint=rxc_text("","rx-util-muted");rxc_hint(c->alarm_hint,rxc_restricted_note);
  gtk_box_pack_end(GTK_BOX(page),c->alarm_hint,FALSE,FALSE,0);
  GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
  c->alarm_rows=box(1,8);
  gtk_container_add(GTK_CONTAINER(scroll),c->alarm_rows);
  gtk_box_pack_start(GTK_BOX(page),scroll,TRUE,TRUE,0);
  rxc_alarms_render(c);
  return page;
}
static GtkWidget *rxc_timer_page(RxClockApp *c) {
  GtkWidget *page=box(1,14),*panel=box(1,10),*inputs=box(0,9),*actions=box(0,8);
  gtk_box_pack_start(GTK_BOX(page),rxc_text("Minuteur","rx-util-title"),FALSE,FALSE,0);
  rx_utility_class(panel,"rx-util-panel");
  c->timer_read=rxc_text("","rx-clock-time");
  gtk_box_pack_start(GTK_BOX(panel),c->timer_read,FALSE,FALSE,0);
  GtkWidget **spins[]={&c->timer_h,&c->timer_m,&c->timer_s};
  const char *names[]={"Heures","Minutes","Secondes"};
  for (guint i=0;i<3;i++) {
    GtkWidget *field=box(1,3);
    *spins[i]=rxc_spin(0,i?59:23,i==1?5:0,names[i]);
    gtk_box_pack_start(GTK_BOX(field),rxc_text(names[i],"rx-util-muted"),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(field),*spins[i],FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(inputs),field,TRUE,TRUE,0);
    g_signal_connect(*spins[i],"value-changed",G_CALLBACK(rxc_timer_input_changed),c);
  }
  gtk_box_pack_start(GTK_BOX(panel),inputs,FALSE,FALSE,0);
  c->timer_button=rxc_button("Démarrer","rx-util-accent");
  GtkWidget *reset=rxc_button("Réinitialiser",NULL);
  g_signal_connect(c->timer_button,"clicked",G_CALLBACK(rxc_timer_toggle),c);
  g_signal_connect(reset,"clicked",G_CALLBACK(rxc_timer_reset),c);
  gtk_box_pack_start(GTK_BOX(actions),c->timer_button,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(actions),reset,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(panel),actions,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(page),panel,FALSE,FALSE,0);
  GtkWidget *hint=rxc_text("","rx-util-muted");rxc_hint(hint,rxc_restricted_note);
  gtk_box_pack_start(GTK_BOX(page),hint,FALSE,FALSE,0);
  rxc_timer_input_changed(NULL,c);
  return page;
}
static GtkWidget *rxc_chrono_page(RxClockApp *c) {
  GtkWidget *page=box(1,14),*panel=box(1,12),*actions=box(0,8);
  gtk_box_pack_start(GTK_BOX(page),rxc_text("Chronomètre","rx-util-title"),FALSE,FALSE,0);
  rx_utility_class(panel,"rx-util-panel");
  c->chrono_read=rxc_text("00:00:00.00","rx-clock-time");
  gtk_box_pack_start(GTK_BOX(panel),c->chrono_read,FALSE,FALSE,0);
  c->chrono_button=rxc_button("Démarrer","rx-util-accent");
  c->lap_button=rxc_button("Tour",NULL);
  GtkWidget *reset=rxc_button("Réinitialiser",NULL);
  g_signal_connect(c->chrono_button,"clicked",G_CALLBACK(rxc_chrono_toggle),c);
  g_signal_connect(c->lap_button,"clicked",G_CALLBACK(rxc_chrono_lap),c);
  g_signal_connect(reset,"clicked",G_CALLBACK(rxc_chrono_reset),c);
  gtk_widget_set_sensitive(c->lap_button,FALSE);
  gtk_box_pack_start(GTK_BOX(actions),c->chrono_button,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(actions),c->lap_button,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(actions),reset,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(panel),actions,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(page),panel,FALSE,FALSE,0);
  GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
  c->laps=box(1,7);
  gtk_container_add(GTK_CONTAINER(scroll),c->laps);
  gtk_box_pack_start(GTK_BOX(page),scroll,TRUE,TRUE,0);
  return page;
}
static GtkWidget *rxc_world(RxClockApp *c) {
  static const char *const cities[]={"Paris","Libreville","Tokyo"};
  static const char *const zones[]={"Europe/Paris","Africa/Libreville","Asia/Tokyo"};
  GtkWidget *side=box(1,9);
  rx_utility_class(side,"rx-util-side");
  gtk_widget_set_size_request(side,235,-1);
  gtk_box_pack_start(GTK_BOX(side),rxc_text("Horloges mondiales","rx-clock-side-title"),FALSE,FALSE,0);
  for (guint i=0;i<G_N_ELEMENTS(zones);i++) {
    c->zones[i]=g_time_zone_new_identifier(zones[i]);
    GtkWidget *row=box(0,6),*city=box(1,3);
    rx_utility_class(row,"rx-util-panel");
    if (i==0) rx_utility_class(row,"rx-clock-primary-city");
    gtk_box_pack_start(GTK_BOX(city),rxc_text(cities[i],"rx-clock-city"),FALSE,FALSE,0);
    c->world_detail[i]=rxc_text(c->zones[i]?"":"Fuseau indisponible","rx-util-muted");
    gtk_box_pack_start(GTK_BOX(city),c->world_detail[i],FALSE,FALSE,0);
    c->world_time[i]=rxc_text(c->zones[i]?"":"–","rx-clock-world-time");
    gtk_box_pack_start(GTK_BOX(row),city,TRUE,TRUE,0);
    gtk_box_pack_end(GTK_BOX(row),c->world_time[i],FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(side),row,FALSE,FALSE,0);
  }
  return side;
}
static void rxc_nav_clicked(GtkButton *w,gpointer user) {
  RxClockApp *c=user;
  for (guint i=0;i<G_N_ELEMENTS(c->nav);i++) {
    GtkStyleContext *style=gtk_widget_get_style_context(c->nav[i]);
    if (c->nav[i]==GTK_WIDGET(w)) {
      gtk_style_context_add_class(style,"rx-clock-rail-active");
      gtk_style_context_add_class(style,"rx-util-active");
      const char *page=g_object_get_data(G_OBJECT(w),"rxc-page");
      gtk_stack_set_visible_child_name(GTK_STACK(c->stack),page);
    } else {
      gtk_style_context_remove_class(style,"rx-clock-rail-active");
      gtk_style_context_remove_class(style,"rx-util-active");
    }
  }
}
static void rx_app_clock(void) {
  app_window("Horloge",1126,674);
  rx_utility_style(window);
  gtk_window_set_icon_name(GTK_WINDOW(window),"preferences-system-time-symbolic");
  GtkWidget *outer=gtk_grid_new(),*rail=box(1,7),*content=box(1,0);
  gtk_container_add(GTK_CONTAINER(window),outer);
  rx_utility_class(rail,"rx-util-rail");rx_utility_class(content,"rx-util-content");
  gtk_widget_set_size_request(rail,226,-1);
  gtk_widget_set_hexpand(content,TRUE);gtk_widget_set_vexpand(content,TRUE);
  gtk_widget_set_hexpand(rail,FALSE);
  gtk_grid_attach(GTK_GRID(outer),rail,0,0,1,1);
  gtk_grid_attach(GTK_GRID(outer),content,1,0,1,1);
  RxClockApp *c=g_new0(RxClockApp,1);c->owner=window;
  c->alarms=g_ptr_array_new_with_free_func(rxc_free_alarm);
  rxc_load(c);
  c->stack=gtk_stack_new();
  gtk_stack_set_homogeneous(GTK_STACK(c->stack),FALSE);
  gtk_box_pack_start(GTK_BOX(content),c->stack,TRUE,TRUE,0);
  GtkWidget *side=rxc_world(c);
  gtk_widget_set_size_request(side,305,-1);gtk_widget_set_hexpand(side,FALSE);
  gtk_grid_attach(GTK_GRID(outer),side,2,0,1,1);
  const char *const ids[]={"clock","alarms","timer","stopwatch"};
  const char *const names[]={"Horloge","Alarmes","Minuteur","Chronomètre"};
  const char *const icons[]={"preferences-system-time-symbolic","alarm-symbolic","appointment-soon-symbolic","document-open-recent-symbolic"};
  GtkWidget *pages[]={rxc_local_page(c),rxc_alarms_page(c),rxc_timer_page(c),rxc_chrono_page(c)};
  for (guint i=0;i<G_N_ELEMENTS(ids);i++) {
    gtk_stack_add_named(GTK_STACK(c->stack),pages[i],ids[i]);
    c->nav[i]=nav_button(names[i],icons[i]);
    rx_utility_class(c->nav[i],"rx-util-nav");
    g_object_set_data(G_OBJECT(c->nav[i]),"rxc-page",(gpointer)ids[i]);
    g_signal_connect(c->nav[i],"clicked",G_CALLBACK(rxc_nav_clicked),c);
    gtk_box_pack_start(GTK_BOX(rail),c->nav[i],FALSE,FALSE,0);
  }
  GtkWidget *settings=nav_button("Paramètres","emblem-system-symbolic");
  rx_utility_class(settings,"rx-util-nav");
  g_signal_connect(settings,"clicked",G_CALLBACK(rx_utility_appearance),NULL);
  gtk_box_pack_end(GTK_BOX(rail),settings,FALSE,FALSE,0);
  gtk_widget_show_all(c->stack);
  rxc_nav_clicked(GTK_BUTTON(c->nav[rx_test_demo()?1:0]),c);
  g_object_set_data_full(G_OBJECT(window),"rx-clock-app",c,rxc_free);
  rxc_refresh(c);
  c->refresh=g_timeout_add(75,rxc_refresh,c);
}
#endif
