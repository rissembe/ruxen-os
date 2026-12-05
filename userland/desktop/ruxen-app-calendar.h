#ifndef RUXEN_APP_CALENDAR_H
#define RUXEN_APP_CALENDAR_H
#include <glib/gstdio.h>

/* Calendrier local : les événements restent compatibles avec À venir. */
enum { RX_CALENDAR_MONTH, RX_CALENDAR_WEEK, RX_CALENDAR_DAY, RX_CALENDAR_CATEGORIES = 4 };
static const char *rx_calendar_months[] = {
  "janvier","février","mars","avril","mai","juin",
  "juillet","août","septembre","octobre","novembre","décembre"
};
static const char *rx_calendar_days[] = {
  "lundi","mardi","mercredi","jeudi","vendredi","samedi","dimanche"
};
static const char *rx_calendar_categories[] = {"Travail","Projets","Personnel","Rappels"};
static const char *rx_calendar_category_marks[] = {"#65a8f4","#bf91f4","#6cc6a1","#ffb65c"};

typedef struct { GDateTime *when; char *title; guint category; } RxCalendarEvent;
typedef struct {
  GtkWidget *frame,*rail,*side,*grid,*mini,*month_caption,*date_caption,*events,*upcoming,*note,*note_status;
  GtkWidget *note_save;
  GDateTime *selected;
  GPtrArray *appointments;
  GKeyFile *local;
  char *path,*agenda_raw;
  guint refresh;
  gint mode;
  gboolean show[RX_CALENDAR_CATEGORIES], updating, note_dirty;
} RxCalendar;

static void rx_calendar_event_free(gpointer data) {
  RxCalendarEvent *e=data; g_date_time_unref(e->when); g_free(e->title); g_free(e);
}
static gint rx_calendar_sort(gconstpointer a,gconstpointer b) {
  const RxCalendarEvent *x=*(RxCalendarEvent *const *)a,*y=*(RxCalendarEvent *const *)b;
  return g_date_time_compare(x->when,y->when);
}
static char *rx_calendar_day_key(GDateTime *t) {
  return g_date_time_format(t,"%Y-%m-%d");
}
static gboolean rx_calendar_same_day(GDateTime *a,GDateTime *b) {
  return g_date_time_get_year(a)==g_date_time_get_year(b) &&
    g_date_time_get_day_of_year(a)==g_date_time_get_day_of_year(b);
}
static char *rx_calendar_event_key(const char *iso,const char *escaped) {
  char *raw=g_strconcat(iso,"|",escaped,NULL);
  char *sum=g_compute_checksum_for_string(G_CHECKSUM_SHA256,raw,-1);
  g_free(raw); return sum;
}
static GPtrArray *rx_calendar_parse(const char *raw,GKeyFile *local) {
  GPtrArray *out=g_ptr_array_new_with_free_func(rx_calendar_event_free);
  GTimeZone *zone=g_time_zone_new_local(); char **rows=g_strsplit(raw,";",-1);
  for(guint i=0;rows[i]&&i<24;i++) {
    char **p=g_strsplit(rows[i],"|",2);
    if(p[0]&&p[1]) {
      GDateTime *stamp=g_date_time_new_from_iso8601(p[0],zone);
      char *name=g_uri_unescape_string(p[1],NULL);
      if(stamp&&name&&*name&&g_utf8_validate(name,-1,NULL)) {
        RxCalendarEvent *e=g_new0(RxCalendarEvent,1);
        e->when=g_date_time_to_local(stamp); e->title=name;
        char *key=rx_calendar_event_key(p[0],p[1]); GError *error=NULL;
        int n=g_key_file_get_integer(local,"Categories",key,&error);
        e->category=error?2:(guint)CLAMP(n,0,RX_CALENDAR_CATEGORIES-1);
        g_clear_error(&error);g_free(key);g_ptr_array_add(out,e);
      } else g_free(name);
      if(stamp)g_date_time_unref(stamp);
    }
    g_strfreev(p);
  }
  g_time_zone_unref(zone);g_strfreev(rows);g_ptr_array_sort(out,rx_calendar_sort);
  return out;
}
static gboolean rx_calendar_save_local(RxCalendar *c) {
  char *directory=g_path_get_dirname(c->path);
  gboolean ready=g_mkdir_with_parents(directory,0700)==0;g_free(directory);
  if(!ready)return FALSE;
  gsize len=0;char *data=g_key_file_to_data(c->local,&len,NULL);
  gboolean ok=g_file_set_contents_full(c->path,data,len,
    G_FILE_SET_CONTENTS_CONSISTENT|G_FILE_SET_CONTENTS_DURABLE,0600,NULL);
  g_free(data);return ok;
}
static gboolean rx_calendar_save_note(RxCalendar *c) {
  if(!c->note_dirty)return TRUE;
  GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(c->note));GtkTextIter a,b;
  gtk_text_buffer_get_bounds(buf,&a,&b);
  char *note=gtk_text_buffer_get_text(buf,&a,&b,FALSE),*key=rx_calendar_day_key(c->selected);
  if(*note)g_key_file_set_string(c->local,"Notes",key,note);
  else g_key_file_remove_key(c->local,"Notes",key,NULL);
  gboolean ok=rx_calendar_save_local(c);
  gtk_label_set_text(GTK_LABEL(c->note_status),ok?"Note enregistrée.":"Échec d’enregistrement.");
  if(ok){c->note_dirty=FALSE;gtk_widget_set_sensitive(c->note_save,FALSE);}
  g_free(note);g_free(key);return ok;
}
static void rx_calendar_note_changed(GtkTextBuffer *buffer,gpointer data) {
  (void)buffer;RxCalendar *c=data;if(c->updating)return;
  c->note_dirty=TRUE;gtk_widget_set_sensitive(c->note_save,TRUE);
  gtk_label_set_text(GTK_LABEL(c->note_status),"");
}
static void rx_calendar_note_click(GtkButton *button,gpointer data) {
  (void)button;rx_calendar_save_note(data);
}
static gboolean rx_calendar_can_close(GtkWidget *widget,GdkEvent *event,gpointer data) {
  (void)widget;(void)event;return !rx_calendar_save_note(data);
}
static void rx_calendar_free(gpointer data) {
  RxCalendar *c=data;if(c->refresh)g_source_remove(c->refresh);
  g_date_time_unref(c->selected);g_ptr_array_unref(c->appointments);
  g_key_file_unref(c->local);g_free(c->path);g_free(c->agenda_raw);g_free(c);
}
static GtkWidget *rx_calendar_label(const char *text,const char *class_name) {
  GtkWidget *l=gtk_label_new(text);gtk_label_set_xalign(GTK_LABEL(l),0);
  gtk_widget_set_halign(l,GTK_ALIGN_FILL);
  if(class_name)rx_utility_class(l,class_name);
  return l;
}
static void rx_calendar_clear(GtkWidget *box_widget) {
  GList *children=gtk_container_get_children(GTK_CONTAINER(box_widget));
  for(GList *l=children;l;l=l->next)gtk_widget_destroy(l->data);
  g_list_free(children);
}
static void rx_calendar_render(RxCalendar *c);
static void rx_calendar_select(RxCalendar *c,GDateTime *stamp) {
  if(rx_calendar_same_day(c->selected,stamp))return;
  if(!rx_calendar_save_note(c))return;
  g_date_time_unref(c->selected);c->selected=g_date_time_ref(stamp);
  char *key=rx_calendar_day_key(stamp);
  char *text=g_key_file_get_string(c->local,"Notes",key,NULL);
  c->updating=TRUE;
  gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(c->note)),text?text:"",-1);
  c->updating=FALSE;
  gtk_label_set_text(GTK_LABEL(c->note_status),"");
  g_free(text);g_free(key);rx_calendar_render(c);
}
static void rx_calendar_choose(GtkButton *button,gpointer data) {
  GDateTime *stamp=g_object_get_data(G_OBJECT(button),"rx-calendar-date");
  if(stamp) {
    stamp=g_date_time_ref(stamp);
    rx_calendar_select(data,stamp);
    g_date_time_unref(stamp);
  }
}
static void rx_calendar_mark_date(GtkWidget *button,GDateTime *stamp,RxCalendar *c) {
  g_object_set_data_full(G_OBJECT(button),"rx-calendar-date",g_date_time_ref(stamp),(GDestroyNotify)g_date_time_unref);
  g_signal_connect(button,"clicked",G_CALLBACK(rx_calendar_choose),c);
}
static GtkWidget *rx_calendar_category_dot(guint category) {
  GtkWidget *dot=rx_calendar_label("●","rx-calendar-dot");
  char *markup=g_strdup_printf("<span foreground=\"%s\">●</span>",rx_calendar_category_marks[category]);
  gtk_label_set_markup(GTK_LABEL(dot),markup);g_free(markup);return dot;
}
static GtkWidget *rx_calendar_event_card(RxCalendarEvent *e,gboolean short_form) {
  GtkWidget *card=box(0,8),*text=box(1,3);
  rx_utility_class(card,short_form?"rx-calendar-upcoming":"rx-util-panel");
  gtk_box_pack_start(GTK_BOX(card),rx_calendar_category_dot(e->category),FALSE,FALSE,0);
  char *time=g_date_time_format(e->when,short_form?"%d/%m · %H:%M":"%H:%M");
  GtkWidget *title=rx_calendar_label(e->title,NULL);
  gtk_label_set_ellipsize(GTK_LABEL(title),PANGO_ELLIPSIZE_END);
  gtk_widget_set_tooltip_text(title,e->title);
  gtk_box_pack_start(GTK_BOX(text),title,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(text),rx_calendar_label(time,"rx-util-muted"),FALSE,FALSE,0);
  g_free(time);gtk_box_pack_start(GTK_BOX(card),text,TRUE,TRUE,0);return card;
}
static GtkWidget *rx_calendar_queue_view(RxCalendar *c) {
  GtkWidget *body=box(1,9);guint count=0;
  for(guint i=0;i<c->appointments->len;i++) {
    RxCalendarEvent *e=g_ptr_array_index(c->appointments,i);
    if(c->show[e->category]&&rx_calendar_same_day(e->when,c->selected)) {
      gtk_box_pack_start(GTK_BOX(body),rx_calendar_event_card(e,FALSE),FALSE,FALSE,0);
      count++;
    }
  }
  if(!count)gtk_box_pack_start(GTK_BOX(body),rx_calendar_label("Aucun événement pour cette journée.","rx-util-muted"),FALSE,FALSE,0);
  return body;
}
static GtkWidget *rx_calendar_cell(RxCalendar *c,GDateTime *date,gboolean same_month,gboolean wide) {
  GtkWidget *button=gtk_button_new(),*content=box(1,4);
  rx_utility_class(button,"rx-calendar-cell");
  if(!same_month)rx_utility_class(button,"rx-calendar-adjacent");
  if(rx_calendar_same_day(c->selected,date))rx_utility_class(button,"rx-calendar-chosen");
  GDateTime *now=g_date_time_new_now_local();
  if(rx_calendar_same_day(now,date))rx_utility_class(button,"rx-calendar-today");
  g_date_time_unref(now);
  char *caption=g_strdup_printf("%d",g_date_time_get_day_of_month(date));
  GtkWidget *day=gtk_label_new(caption);g_free(caption);
  gtk_widget_set_halign(day,GTK_ALIGN_END);
  gtk_box_pack_start(GTK_BOX(content),day,FALSE,FALSE,0);
  guint found=0;
  for(guint i=0;i<c->appointments->len;i++) {
    RxCalendarEvent *e=g_ptr_array_index(c->appointments,i);
    if(!c->show[e->category]||!rx_calendar_same_day(e->when,date))continue;
    if(found++>=2&&!wide)continue;
    GtkWidget *row=box(0,4),*title=rx_calendar_label(e->title,"rx-calendar-cell-title");
    gtk_label_set_ellipsize(GTK_LABEL(title),PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(title,e->title);
    gtk_box_pack_start(GTK_BOX(row),rx_calendar_category_dot(e->category),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(row),title,TRUE,TRUE,0);
    gtk_box_pack_start(GTK_BOX(content),row,FALSE,FALSE,0);
  }
  if(!wide&&found>2) {
    char *more=g_strdup_printf("+%u",found-2);
    gtk_box_pack_start(GTK_BOX(content),rx_calendar_label(more,"rx-util-muted"),FALSE,FALSE,0);
    g_free(more);
  }
  gtk_widget_set_valign(content,GTK_ALIGN_FILL);
  gtk_widget_set_vexpand(content,TRUE);gtk_widget_set_hexpand(content,TRUE);
  gtk_container_add(GTK_CONTAINER(button),content);
  gtk_widget_set_hexpand(button,TRUE);gtk_widget_set_vexpand(button,TRUE);
  gtk_widget_set_valign(button,GTK_ALIGN_FILL);
  gtk_widget_set_size_request(button,-1,wide?110:52);
  rx_calendar_mark_date(button,date,c);return button;
}
static void rx_calendar_render(RxCalendar *c) {
  int y=g_date_time_get_year(c->selected),m=g_date_time_get_month(c->selected);
  char *month=g_strdup_printf("%s %d",rx_calendar_months[m-1],y);
  gunichar first=g_unichar_toupper(g_utf8_get_char(month));
  char cap[7]={0};g_unichar_to_utf8(first,cap);
  char *caption=g_strconcat(cap,g_utf8_next_char(month),NULL);
  gtk_label_set_text(GTK_LABEL(c->month_caption),caption);g_free(month);g_free(caption);
  char *selected=g_strdup_printf("%s %d %s %d",rx_calendar_days[g_date_time_get_day_of_week(c->selected)-1],
    g_date_time_get_day_of_month(c->selected),rx_calendar_months[m-1],y);
  gtk_label_set_text(GTK_LABEL(c->date_caption),selected);g_free(selected);
  c->updating=TRUE;
  gtk_calendar_select_month(GTK_CALENDAR(c->mini),m-1,y);
  gtk_calendar_select_day(GTK_CALENDAR(c->mini),g_date_time_get_day_of_month(c->selected));
  gtk_calendar_clear_marks(GTK_CALENDAR(c->mini));
  for(guint i=0;i<c->appointments->len;i++) {
    RxCalendarEvent *e=g_ptr_array_index(c->appointments,i);
    if(c->show[e->category]&&g_date_time_get_year(e->when)==y&&g_date_time_get_month(e->when)==m)
      gtk_calendar_mark_day(GTK_CALENDAR(c->mini),g_date_time_get_day_of_month(e->when));
  }
  c->updating=FALSE;
  rx_calendar_clear(c->grid);
  if(c->mode==RX_CALENDAR_DAY) {
    gtk_grid_attach(GTK_GRID(c->grid),rx_calendar_queue_view(c),0,0,1,1);
  } else {
    static const char *week[]={"Lun.","Mar.","Mer.","Jeu.","Ven.","Sam.","Dim."};
    gboolean mono=c->mode==RX_CALENDAR_WEEK;
    GDateTime *base=mono?g_date_time_ref(c->selected):g_date_time_new_local(y,m,1,12,0,0);
    GDateTime *firstday=g_date_time_add_days(base,1-g_date_time_get_day_of_week(base));
    for(guint i=0;i<7;i++) {
      GtkWidget *weekday=gtk_label_new(week[i]);rx_utility_class(weekday,"rx-util-muted");
      gtk_widget_set_margin_top(weekday,6);gtk_widget_set_margin_bottom(weekday,6);
      gtk_grid_attach(GTK_GRID(c->grid),weekday,i,0,1,1);
    }
    guint weeks=mono?1:(g_date_time_get_day_of_week(base)-1+
      g_date_get_days_in_month((GDateMonth)m,(GDateYear)y)+6)/7;
    for(guint i=0;i<weeks*7;i++) {
      GDateTime *d=g_date_time_add_days(firstday,i);
      gtk_grid_attach(GTK_GRID(c->grid),rx_calendar_cell(c,d,g_date_time_get_month(d)==m,mono),
                      i%7,1+i/7,1,1);
      g_date_time_unref(d);
    }
    g_date_time_unref(base);g_date_time_unref(firstday);
  }
  rx_calendar_clear(c->events);
  gtk_box_pack_start(GTK_BOX(c->events),rx_calendar_queue_view(c),FALSE,FALSE,0);
  rx_calendar_clear(c->upcoming);
  GDateTime *now=g_date_time_new_now_local();guint shown=0;
  for(guint i=0;i<c->appointments->len&&shown<3;i++) {
    RxCalendarEvent *e=g_ptr_array_index(c->appointments,i);
    if(c->show[e->category]&&g_date_time_compare(e->when,now)>=0) {
      GtkWidget *b=gtk_button_new();rx_utility_class(b,"rx-calendar-upcoming-button");
      gtk_container_add(GTK_CONTAINER(b),rx_calendar_event_card(e,TRUE));
      rx_calendar_mark_date(b,e->when,c);gtk_box_pack_start(GTK_BOX(c->upcoming),b,FALSE,FALSE,0);shown++;
    }
  }
  if(!shown)gtk_box_pack_start(GTK_BOX(c->upcoming),rx_calendar_label("Aucun rendez-vous à venir.","rx-util-muted"),FALSE,FALSE,0);
  g_date_time_unref(now);
  gtk_widget_show_all(c->grid);gtk_widget_show_all(c->events);gtk_widget_show_all(c->upcoming);
}
static gboolean rx_calendar_reload(gpointer data) {
  RxCalendar *c=data;char *raw=pref_string("desktop-agenda","");
  if(g_strcmp0(raw,c->agenda_raw)) {
    g_free(c->agenda_raw);g_ptr_array_unref(c->appointments);c->agenda_raw=raw;
    c->appointments=rx_calendar_parse(raw,c->local);rx_calendar_render(c);
  }else g_free(raw);
  return G_SOURCE_CONTINUE;
}
static void rx_calendar_mini_choose(GtkCalendar *mini,gpointer data) {
  RxCalendar *c=data;if(c->updating)return;
  guint y,m,d;gtk_calendar_get_date(mini,&y,&m,&d);
  d=CLAMP(d,1,g_date_get_days_in_month((GDateMonth)(m+1),(GDateYear)y));
  GDateTime *t=g_date_time_new_local(y,m+1,d,12,0,0);
  if(t){rx_calendar_select(c,t);g_date_time_unref(t);}
}
static void rx_calendar_move(GtkButton *button,gpointer data) {
  RxCalendar *c=data;
  gint step=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),"rx-calendar-step"));
  GDateTime *t=step==0?g_date_time_new_now_local():
    c->mode==RX_CALENDAR_MONTH?g_date_time_add_months(c->selected,step):
    g_date_time_add_days(c->selected,step*(c->mode==RX_CALENDAR_WEEK?7:1));
  if(t){rx_calendar_select(c,t);g_date_time_unref(t);}
}
static void rx_calendar_mode(GtkToggleButton *button,gpointer data) {
  RxCalendar *c=data;
  if(gtk_toggle_button_get_active(button)) {
    c->mode=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),"rx-calendar-mode"));
    rx_calendar_render(c);
  }
}
static void rx_calendar_filter(GtkToggleButton *button,gpointer data) {
  RxCalendar *c=data;
  guint cat=GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button),"rx-calendar-category"));
  c->show[cat]=gtk_toggle_button_get_active(button);rx_calendar_render(c);
}
static void rx_calendar_add(GtkButton *button,gpointer data) {
  (void)button;RxCalendar *c=data;
  GtkWidget *dlg=gtk_dialog_new_with_buttons("Nouvel événement",
    GTK_WINDOW(gtk_widget_get_toplevel(c->frame)),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
    "Annuler",GTK_RESPONSE_CANCEL,"Ajouter",GTK_RESPONSE_ACCEPT,NULL);
  GtkWidget *content=gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  gtk_container_set_border_width(GTK_CONTAINER(content),16);gtk_box_set_spacing(GTK_BOX(content),8);
  GtkWidget *name=gtk_entry_new(),*time=gtk_entry_new(),*cat=gtk_combo_box_text_new();
  GtkWidget *msg=rx_calendar_label("L’événement sera enregistré sur cet ordinateur.","rx-util-muted");
  gtk_entry_set_placeholder_text(GTK_ENTRY(name),"Titre de l’événement");
  gtk_entry_set_max_length(GTK_ENTRY(name),72);gtk_entry_set_activates_default(GTK_ENTRY(name),TRUE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(time),"AAAA-MM-JJ HH:MM");gtk_entry_set_max_length(GTK_ENTRY(time),16);
  char *day=rx_calendar_day_key(c->selected);char *suggested=g_strconcat(day," 09:00",NULL);
  gtk_entry_set_text(GTK_ENTRY(time),suggested);g_free(day);g_free(suggested);
  for(guint i=0;i<RX_CALENDAR_CATEGORIES;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cat),rx_calendar_categories[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(cat),2);
  gtk_box_pack_start(GTK_BOX(content),name,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(content),time,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(content),cat,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(content),msg,FALSE,FALSE,0);
  gtk_dialog_set_default_response(GTK_DIALOG(dlg),GTK_RESPONSE_ACCEPT);
  gtk_widget_show_all(dlg);
  while(gtk_dialog_run(GTK_DIALOG(dlg))==GTK_RESPONSE_ACCEPT) {
    int y,m,d,h,mi;char extra;char *title=g_strdup(gtk_entry_get_text(GTK_ENTRY(name)));
    g_strstrip(title);const char *entry=gtk_entry_get_text(GTK_ENTRY(time));GDateTime *stamp=NULL;
    if(strlen(entry)==16&&sscanf(entry,"%4d-%2d-%2d %2d:%2d%c",&y,&m,&d,&h,&mi,&extra)==5&&y>=1900&&y<=2199)
      stamp=g_date_time_new_local(y,m,d,h,mi,0);
    if(!stamp||!*title){gtk_label_set_text(GTK_LABEL(msg),"Saisis un titre et une date valide (AAAA-MM-JJ HH:MM).");g_free(title);if(stamp)g_date_time_unref(stamp);continue;}
    char *raw=pref_string("desktop-agenda",""),**existing=g_strsplit(raw,";",-1);
    guint count=0;GString *next=g_string_new(NULL);
    for(guint i=0;existing[i];i++)if(*existing[i]){
      if(next->len)g_string_append_c(next,';');
      g_string_append(next,existing[i]);count++;
    }
    g_strfreev(existing);g_free(raw);
    if(count>=24) {
      gtk_label_set_text(GTK_LABEL(msg),"L’agenda local contient déjà 24 événements.");
      g_string_free(next,TRUE);g_date_time_unref(stamp);g_free(title);continue;
    }
    char *iso=g_date_time_format_iso8601(stamp),*safe=g_uri_escape_string(title,NULL,FALSE);
    char *key=rx_calendar_event_key(iso,safe);
    g_key_file_set_integer(c->local,"Categories",key,gtk_combo_box_get_active(GTK_COMBO_BOX(cat)));
    gboolean saved=rx_calendar_save_local(c);
    if(!saved) {
      g_key_file_remove_key(c->local,"Categories",key,NULL);
      gtk_label_set_text(GTK_LABEL(msg),"Impossible de sauvegarder cet événement.");
      g_free(key);g_free(iso);g_free(safe);g_string_free(next,TRUE);
      g_date_time_unref(stamp);g_free(title);continue;
    }
    if(next->len)g_string_append_c(next,';');
    g_string_append_printf(next,"%s|%s",iso,safe);pref_set("desktop-agenda",next->str);
    char *actual=pref_string("desktop-agenda","");gboolean recorded=!g_strcmp0(actual,next->str);
    g_free(actual);g_free(key);g_free(iso);g_free(safe);g_string_free(next,TRUE);g_free(title);
    if(!recorded){gtk_label_set_text(GTK_LABEL(msg),"Impossible d’écrire dans l’agenda.");g_date_time_unref(stamp);continue;}
    rx_calendar_reload(c);rx_calendar_select(c,stamp);
    g_date_time_unref(stamp);break;
  }
  gtk_widget_destroy(dlg);
}
static GtkWidget *rx_calendar_nav(const char *text,gint step,RxCalendar *c) {
  GtkWidget *button=gtk_button_new_with_label(text);
  g_object_set_data(G_OBJECT(button),"rx-calendar-step",GINT_TO_POINTER(step));
  g_signal_connect(button,"clicked",G_CALLBACK(rx_calendar_move),c);
  if(step)gtk_widget_set_tooltip_text(button,step<0?"Période précédente":"Période suivante");
  return button;
}
static GtkWidget *rx_calendar_insets(GtkWidget *node,int pixels) {
  gtk_widget_set_margin_start(node,pixels);gtk_widget_set_margin_end(node,pixels);
  gtk_widget_set_margin_top(node,pixels);gtk_widget_set_margin_bottom(node,pixels);return node;
}
static void rx_calendar_fit(GtkWidget *widget,GtkAllocation *a,gpointer data) {
  (void)widget;RxCalendar *c=data;
  gtk_widget_set_visible(c->rail,a->width>=850);
}
static void rx_calendar_css(void) {
  static gboolean installed;
  if(installed)return;
  GtkCssProvider *provider=gtk_css_provider_new();
  GError *error=NULL;
  if(gtk_css_provider_load_from_data(provider,
      ".rx-calendar-app .rx-calendar-section {font-weight:700;font-size:16px;}"
      ".rx-calendar-app .rx-calendar-date {font-weight:800;font-size:19px;}"
      ".rx-calendar-app .rx-calendar-cell-title {font-size:10px;}"
      ".rx-calendar-app .rx-calendar-dot {font-size:9px;}"
      ".rx-calendar-app .rx-calendar-cell {border-radius:1px;padding:5px 6px;}"
      ".rx-calendar-app .rx-calendar-today {font-weight:800;}"
      ".rx-cal-dark .rx-calendar-app .rx-calendar-cell {border-color:#333945;background:#1a1f27;}"
      ".rx-cal-dark .rx-calendar-app .rx-calendar-cell:hover {background:#262e39;}"
      ".rx-cal-dark .rx-calendar-app .rx-calendar-adjacent {background:#151923;}"
      ".rx-cal-light .rx-calendar-app .rx-calendar-cell {border-color:#ded6c8;background:#fffcf6;}"
      ".rx-cal-light .rx-calendar-app .rx-calendar-cell:hover {background:#f3e8d8;}"
      ".rx-cal-light .rx-calendar-app .rx-calendar-adjacent {background:#f0ebe0;}"
      ".rx-utility.rx-util-dark .rx-calendar-app .rx-calendar-cell {border-color:#333945;background:#1a1f27;}"
      ".rx-utility.rx-util-dark .rx-calendar-app .rx-calendar-cell:hover {background:#262e39;}"
      ".rx-utility.rx-util-dark .rx-calendar-app .rx-calendar-adjacent {background:#151923;}"
      ".rx-utility.rx-util-light .rx-calendar-app .rx-calendar-cell {border-color:#ded6c8;background:#fffcf6;}"
      ".rx-utility.rx-util-light .rx-calendar-app .rx-calendar-cell:hover {background:#f3e8d8;}"
      ".rx-utility.rx-util-light .rx-calendar-app .rx-calendar-adjacent {background:#f0ebe0;}"
      ".rx-calendar-app .rx-calendar-mode:checked,.rx-utility.rx-util-dark .rx-calendar-app .rx-calendar-chosen,"
      ".rx-utility.rx-util-light .rx-calendar-app .rx-calendar-chosen {background:rgba(222,156,75,.22);border-color:#c78d47;}"
      ".rx-calendar-app calendar {border:1px solid alpha(currentColor,.22);border-radius:8px;}"
      , -1,&error)) {
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+18);
    installed=TRUE;
  } else {
    g_warning("Thème du calendrier : %s",error->message);
    g_clear_error(&error);
  }
  g_object_unref(provider);
}
static void rx_app_calendar(void) {
  app_window("Calendrier",1210,680);rx_utility_style(window);rx_calendar_css();
  RxCalendar *c=g_new0(RxCalendar,1);c->selected=g_date_time_new_now_local();
  c->local=g_key_file_new();c->path=g_build_filename(g_get_user_config_dir(),"ruxen","calendar-local.ini",NULL);
  g_key_file_load_from_file(c->local,c->path,G_KEY_FILE_NONE,NULL);
  c->agenda_raw=pref_string("desktop-agenda","");c->appointments=rx_calendar_parse(c->agenda_raw,c->local);
  for(guint i=0;i<RX_CALENDAR_CATEGORIES;i++)c->show[i]=TRUE;
  c->frame=box(0,0);c->rail=box(1,10);c->side=box(1,10);GtkWidget *main=box(1,12);
  rx_utility_class(c->frame,"rx-calendar-app");rx_utility_class(c->rail,"rx-util-rail");
  rx_utility_class(main,"rx-util-content");rx_utility_class(c->side,"rx-util-side");
  gtk_widget_set_size_request(c->rail,188,-1);gtk_widget_set_size_request(c->side,220,-1);
  GtkWidget *rail=rx_calendar_insets(box(1,10),14),*mid=rx_calendar_insets(box(1,12),14),
    *side=rx_calendar_insets(box(1,10),14);
  gtk_box_pack_start(GTK_BOX(c->rail),rail,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(main),mid,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(c->side),side,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(c->frame),c->rail,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(c->frame),main,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(c->frame),c->side,FALSE,FALSE,0);
  GtkWidget *add=gtk_button_new_with_label("+ Nouvel événement");rx_utility_class(add,"rx-util-accent");
  g_signal_connect(add,"clicked",G_CALLBACK(rx_calendar_add),c);gtk_box_pack_start(GTK_BOX(rail),add,FALSE,FALSE,0);
  c->mini=gtk_calendar_new();gtk_calendar_set_display_options(GTK_CALENDAR(c->mini),
    GTK_CALENDAR_SHOW_HEADING|GTK_CALENDAR_SHOW_DAY_NAMES);
  g_signal_connect(c->mini,"day-selected",G_CALLBACK(rx_calendar_mini_choose),c);
  g_signal_connect(c->mini,"month-changed",G_CALLBACK(rx_calendar_mini_choose),c);
  gtk_box_pack_start(GTK_BOX(rail),c->mini,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(rail),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(rail),rx_calendar_label("À venir","rx-calendar-section"),FALSE,FALSE,0);
  c->upcoming=box(1,5);gtk_box_pack_start(GTK_BOX(rail),c->upcoming,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(rail),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(rail),rx_calendar_label("Catégories","rx-calendar-section"),FALSE,FALSE,0);
  for(guint i=0;i<RX_CALENDAR_CATEGORIES;i++) {
    GtkWidget *b=gtk_check_button_new(),*row=box(0,6);gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b),TRUE);
    gtk_box_pack_start(GTK_BOX(row),rx_calendar_category_dot(i),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(row),rx_calendar_label(rx_calendar_categories[i],NULL),TRUE,TRUE,0);
    gtk_container_add(GTK_CONTAINER(b),row);
    g_object_set_data(G_OBJECT(b),"rx-calendar-category",GUINT_TO_POINTER(i));
    g_signal_connect(b,"toggled",G_CALLBACK(rx_calendar_filter),c);gtk_box_pack_start(GTK_BOX(rail),b,FALSE,FALSE,0);
  }
  GtkWidget *top=box(0,7);c->month_caption=rx_calendar_label("","rx-util-title");
  gtk_label_set_ellipsize(GTK_LABEL(c->month_caption),PANGO_ELLIPSIZE_END);
  gtk_box_pack_start(GTK_BOX(top),rx_calendar_nav("‹",-1,c),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(top),c->month_caption,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(top),rx_calendar_nav("›",1,c),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(top),rx_calendar_nav("Aujourd’hui",0,c),FALSE,FALSE,0);
  GtkWidget *modes=box(0,4);GtkRadioButton *group=NULL;const char *mode_names[]={"Mois","Semaine","Jour"};
  for(guint i=0;i<G_N_ELEMENTS(mode_names);i++) {
    GtkWidget *mode=gtk_radio_button_new_with_label_from_widget(group,mode_names[i]);
    group=GTK_RADIO_BUTTON(mode);gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(mode),FALSE);
    rx_utility_class(mode,"rx-calendar-mode");
    g_object_set_data(G_OBJECT(mode),"rx-calendar-mode",GINT_TO_POINTER(i));
    g_signal_connect(mode,"toggled",G_CALLBACK(rx_calendar_mode),c);
    gtk_box_pack_start(GTK_BOX(modes),mode,FALSE,FALSE,0);
  }
  GtkWidget *quick=gtk_button_new_with_label("+");
  gtk_widget_set_tooltip_text(quick,"Nouvel événement");g_signal_connect(quick,"clicked",G_CALLBACK(rx_calendar_add),c);
  gtk_box_pack_end(GTK_BOX(modes),quick,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(mid),top,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(mid),modes,FALSE,FALSE,0);
  c->grid=gtk_grid_new();gtk_grid_set_column_homogeneous(GTK_GRID(c->grid),TRUE);
  gtk_grid_set_column_spacing(GTK_GRID(c->grid),1);gtk_grid_set_row_spacing(GTK_GRID(c->grid),1);
  GtkWidget *view=gtk_scrolled_window_new(NULL,NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(view),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(view),c->grid);gtk_box_pack_start(GTK_BOX(mid),view,TRUE,TRUE,0);
  c->date_caption=rx_calendar_label("","rx-calendar-date");gtk_label_set_line_wrap(GTK_LABEL(c->date_caption),TRUE);
  gtk_box_pack_start(GTK_BOX(side),c->date_caption,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  c->events=box(1,8);
  GtkWidget *events_scroll=gtk_scrolled_window_new(NULL,NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(events_scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(events_scroll),270);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(events_scroll),TRUE);
  gtk_container_add(GTK_CONTAINER(events_scroll),c->events);
  gtk_box_pack_start(GTK_BOX(side),events_scroll,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),rx_calendar_label("Notes de la journée","rx-calendar-section"),FALSE,FALSE,0);
  c->note=gtk_text_view_new();gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(c->note),GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_top_margin(GTK_TEXT_VIEW(c->note),8);gtk_text_view_set_left_margin(GTK_TEXT_VIEW(c->note),8);
  gtk_text_view_set_right_margin(GTK_TEXT_VIEW(c->note),8);
  GtkWidget *notes_scroll=gtk_scrolled_window_new(NULL,NULL);
  rx_utility_class(notes_scroll,"rx-util-panel");gtk_widget_set_size_request(notes_scroll,-1,92);
  gtk_container_add(GTK_CONTAINER(notes_scroll),c->note);gtk_box_pack_start(GTK_BOX(side),notes_scroll,FALSE,FALSE,0);
  c->note_save=gtk_button_new_with_label("Enregistrer la note");
  c->note_status=rx_calendar_label("","rx-util-muted");gtk_widget_set_sensitive(c->note_save,FALSE);
  g_signal_connect(c->note_save,"clicked",G_CALLBACK(rx_calendar_note_click),c);
  gtk_box_pack_start(GTK_BOX(side),c->note_save,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),c->note_status,FALSE,FALSE,0);
  char *key=rx_calendar_day_key(c->selected),*initial=g_key_file_get_string(c->local,"Notes",key,NULL);
  gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(c->note)),initial?initial:"",-1);
  g_free(key);g_free(initial);
  g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(c->note)),"changed",G_CALLBACK(rx_calendar_note_changed),c);
  gtk_container_add(GTK_CONTAINER(window),c->frame);
  g_object_set_data_full(G_OBJECT(window),"rx-calendar",c,rx_calendar_free);
  g_signal_connect(window,"delete-event",G_CALLBACK(rx_calendar_can_close),c);
  g_signal_connect(c->frame,"size-allocate",G_CALLBACK(rx_calendar_fit),c);
  c->refresh=g_timeout_add_seconds(8,rx_calendar_reload,c);
  rx_calendar_render(c);
}
#endif
