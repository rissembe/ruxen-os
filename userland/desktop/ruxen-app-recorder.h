#ifndef RUXEN_APP_RECORDER_H
#define RUXEN_APP_RECORDER_H
#include <gdk/gdkx.h>
#include <glib/gstdio.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>

/* Capture X11 locale, déclenchée et arrêtée explicitement depuis la fenêtre. */
typedef struct {
  GtkWidget *win,*state,*clock,*details,*start,*finish,*folder_button,*folder_text,*show_file;
  GSubprocess *proc,*probe;
  char *folder,*temp,*last;
  gint64 started;
  guint ticker, refs;
  gboolean alive,stop_requested,close_requested;
} RxRecorder;
static RxRecorder *rx_recorder_ref(RxRecorder *r) {r->refs++;return r;}
static void rx_recorder_unref(gpointer data) {
  RxRecorder *r=data;
  if(--r->refs)return;
  g_clear_object(&r->proc);g_clear_object(&r->probe);
  g_free(r->folder);g_free(r->temp);g_free(r->last);g_free(r);
}
static GtkWidget *rx_recorder_label(const char *text,const char *cls) {
  GtkWidget *l=gtk_label_new(text);gtk_label_set_xalign(GTK_LABEL(l),0);
  gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);gtk_label_set_line_wrap_mode(GTK_LABEL(l),PANGO_WRAP_WORD_CHAR);
  if(cls)rx_utility_class(l,cls);
  return l;
}
static void rx_recorder_text(RxRecorder *r,const char *state,const char *details) {
  if(!r->alive)return;
  gtk_label_set_text(GTK_LABEL(r->state),state);
  gtk_label_set_text(GTK_LABEL(r->details),details);
}
static void rx_recorder_controls(RxRecorder *r) {
  if(!r->alive)return;
  gboolean busy=r->proc||r->probe;
  gtk_widget_set_sensitive(r->start,!busy);
  gtk_widget_set_sensitive(r->finish,r->proc&&!r->stop_requested);
  gtk_widget_set_sensitive(r->folder_button,!busy);
  gtk_widget_set_sensitive(r->show_file,r->last!=NULL);
  GtkStyleContext *style=gtk_widget_get_style_context(r->state);
  if(r->proc&&!r->stop_requested)gtk_style_context_add_class(style,"rx-recorder-live");
  else gtk_style_context_remove_class(style,"rx-recorder-live");
}
static gboolean rx_recorder_tick(gpointer data) {
  RxRecorder *r=data;
  if(!r->alive||!r->proc){r->ticker=0;return G_SOURCE_REMOVE;}
  gint64 secs=(g_get_monotonic_time()-r->started)/G_USEC_PER_SEC;
  char *formatted=g_strdup_printf("%02" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,
    secs/3600,(secs%3600)/60,secs%60);
  gtk_label_set_text(GTK_LABEL(r->clock),formatted);g_free(formatted);
  return G_SOURCE_CONTINUE;
}
static gboolean rx_recorder_regular(const char *path) {
  GStatBuf st;
  return path&&g_lstat(path,&st)==0&&S_ISREG(st.st_mode)&&st.st_size>0;
}
static char *rx_recorder_default_folder(void) {
  const char *desk=g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP);
  if(desk&&g_file_test(desk,G_FILE_TEST_IS_DIR))return g_strdup(desk);
  char *bureau=g_build_filename(g_get_home_dir(),"Bureau",NULL);
  if(g_file_test(bureau,G_FILE_TEST_IS_DIR))return bureau;
  g_free(bureau);
  const char *videos=g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS);
  if(videos&&g_file_test(videos,G_FILE_TEST_IS_DIR))return g_strdup(videos);
  char *fallback=g_build_filename(g_get_home_dir(),"Vidéos",NULL);
  if(g_mkdir_with_parents(fallback,0700)==0)return fallback;
  g_free(fallback);return g_strdup(g_get_home_dir());
}
static char *rx_recorder_publish(RxRecorder *r,GError **error) {
  GDateTime *now=g_date_time_new_now_local();
  char *stamp=g_date_time_format(now,"%Y-%m-%d %H-%M-%S");g_date_time_unref(now);
  char *path=NULL;GFile *source=g_file_new_for_path(r->temp);
  for(unsigned i=0;i<100;i++) {
    char *name=i?g_strdup_printf("Capture Ruxen %s (%u).mp4",stamp,i+1):
      g_strdup_printf("Capture Ruxen %s.mp4",stamp);
    path=g_build_filename(r->folder,name,NULL);g_free(name);
    GFile *dest=g_file_new_for_path(path);
    gboolean moved=g_file_move(source,dest,G_FILE_COPY_NONE,NULL,NULL,NULL,error);
    g_object_unref(dest);
    if(moved)break;
    g_clear_pointer(&path,g_free);
    if(!g_error_matches(*error,G_IO_ERROR,G_IO_ERROR_EXISTS))break;
    g_clear_error(error);
  }
  g_object_unref(source);g_free(stamp);
  if(!path&&!*error)g_set_error_literal(error,G_IO_ERROR,G_IO_ERROR_EXISTS,"Aucun nom disponible dans ce dossier.");
  return path;
}
static void rx_recorder_complete(RxRecorder *r,gboolean valid) {
  if(valid) {
    GError *err=NULL;char *path=rx_recorder_publish(r,&err);g_clear_pointer(&r->last,g_free);
    if(path) {
      r->last=path;
      char *name=g_path_get_basename(path);
      rx_recorder_text(r,"Capture enregistrée",name);g_free(name);
    } else {
      r->last=g_strdup(r->temp);
      rx_recorder_text(r,"Capture vérifiée, mais non renommée",err->message);
      g_clear_error(&err);
    }
  } else {
    if(r->temp)g_unlink(r->temp);
    rx_recorder_text(r,"Aucune vidéo enregistrée","La capture est vide ou invalide. Vérifie que le dossier est accessible puis réessaie.");
  }
  g_clear_pointer(&r->temp,g_free);
  r->stop_requested=FALSE;
  rx_recorder_controls(r);
  if(r->alive&&r->close_requested&&valid&&r->last&&r->last[0]) {
    const char *base=strrchr(r->last,G_DIR_SEPARATOR);
    if(base&&base[1]!='.')gtk_widget_destroy(r->win);
    else r->close_requested=FALSE;
  } else r->close_requested=FALSE;
}
static void rx_recorder_probed(GObject *source,GAsyncResult *result,gpointer data) {
  RxRecorder *r=data;char *out=NULL;GError *err=NULL;
  gboolean ok=g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source),result,&out,NULL,&err)&&
    g_subprocess_get_successful(G_SUBPROCESS(source))&&out&&!strcmp(g_strstrip(out),"video")&&
    rx_recorder_regular(r->temp);
  g_free(out);g_clear_error(&err);g_clear_object(&r->probe);
  rx_recorder_complete(r,ok);rx_recorder_unref(r);
}
static void rx_recorder_ended(GObject *source,GAsyncResult *result,gpointer data) {
  RxRecorder *r=data;GError *err=NULL;
  gboolean waited=g_subprocess_wait_finish(G_SUBPROCESS(source),result,&err);
  gboolean stopped=r->stop_requested;
  if(r->ticker){g_source_remove(r->ticker);r->ticker=0;}
  g_clear_object(&r->proc);
  g_clear_error(&err);
  if(waited&&stopped&&rx_recorder_regular(r->temp)) {
    char *probe=g_find_program_in_path("ffprobe");
    if(probe)r->probe=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,
      NULL,probe,"-v","error","-select_streams","v:0","-show_entries","stream=codec_type",
      "-of","csv=p=0",r->temp,NULL);
    g_free(probe);
    if(r->probe) {
      rx_recorder_text(r,"Vérification de la vidéo…","Le fichier n’est pas encore prêt.");
      rx_recorder_controls(r);
      g_subprocess_communicate_utf8_async(r->probe,NULL,NULL,rx_recorder_probed,rx_recorder_ref(r));
    } else rx_recorder_complete(r,FALSE);
  } else {
    rx_recorder_complete(r,FALSE);
    if(!stopped)rx_recorder_text(r,"L’enregistrement s’est interrompu","Aucune vidéo n’a été publiée.");
  }
  rx_recorder_unref(r);
}
static gboolean rx_recorder_display(char **display,char **size) {
  GdkDisplay *screen=gdk_display_get_default();
  if(!screen||!GDK_IS_X11_DISPLAY(screen))return FALSE;
  Display *x=gdk_x11_display_get_xdisplay(screen);
  if(!x)return FALSE;
  *display=g_strdup(DisplayString(x));
  int id=DefaultScreen(x);
  *size=g_strdup_printf("%dx%d",DisplayWidth(x,id),DisplayHeight(x,id));
  return TRUE;
}
static void rx_recorder_start(GtkButton *unused,gpointer data) {
  (void)unused;RxRecorder *r=data;
  if(r->proc||r->probe)return;
  char *screen=NULL,*size=NULL;
  if(!rx_recorder_display(&screen,&size)) {
    rx_recorder_text(r,"Écran non compatible","Cette version enregistre les sessions Ruxen X11 seulement.");return;
  }
  char *encoder=g_find_program_in_path("ffmpeg"),*probe=g_find_program_in_path("ffprobe");
  if(!encoder||!probe) {
    rx_recorder_text(r,"Encodeur non disponible","FFmpeg et FFprobe sont nécessaires pour enregistrer et vérifier la vidéo.");
    g_free(encoder);g_free(probe);g_free(screen);g_free(size);return;
  }
  g_free(probe);
  r->temp=g_build_filename(r->folder,".ruxen-screen-XXXXXX",NULL);
  int fd=g_mkstemp_full(r->temp,O_RDWR,0600);
  if(fd<0) {
    rx_recorder_text(r,"Dossier non accessible","Choisis un dossier local dans lequel tu peux écrire.");
  } else {
    close(fd);
    GError *err=NULL;
    r->proc=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,
      &err,encoder,"-nostdin","-hide_banner","-loglevel","error","-y","-f","x11grab",
      "-framerate","24","-video_size",size,"-i",screen,
      "-an","-c:v","libx264","-preset","ultrafast","-threads","2","-pix_fmt","yuv420p",
      "-vf","pad=ceil(iw/2)*2:ceil(ih/2)*2","-movflags","+faststart","-f","mp4",r->temp,NULL);
    if(r->proc) {
      r->started=g_get_monotonic_time();r->stop_requested=FALSE;
      gtk_label_set_text(GTK_LABEL(r->clock),"00:00:00");
      rx_recorder_text(r,"● Enregistrement en cours","Tout l’écran est capturé jusqu’à ce que tu appuies sur Arrêter. Aucun son n’est enregistré.");
      rx_recorder_controls(r);
      r->ticker=g_timeout_add_seconds(1,rx_recorder_tick,r);
      g_subprocess_wait_async(r->proc,NULL,rx_recorder_ended,rx_recorder_ref(r));
    } else {
      g_unlink(r->temp);
      rx_recorder_text(r,"Impossible de démarrer",err?err->message:"Encodeur indisponible.");
      g_clear_error(&err);
    }
  }
  if(!r->proc)g_clear_pointer(&r->temp,g_free);
  g_free(encoder);g_free(size);g_free(screen);
}
static void rx_recorder_stop(GtkButton *unused,gpointer data) {
  (void)unused;RxRecorder *r=data;
  if(!r->proc||r->stop_requested)return;
  r->stop_requested=TRUE;
  rx_recorder_text(r,"Arrêt en cours…","La vidéo se termine. Ne ferme pas la session.");
  rx_recorder_controls(r);
  g_subprocess_send_signal(r->proc,SIGINT);
}
static gboolean rx_recorder_delete(GtkWidget *widget,GdkEvent *event,gpointer data) {
  (void)event;RxRecorder *r=data;
  if(!r->proc&&!r->probe)return FALSE;
  if(r->stop_requested||r->probe)return TRUE;
  GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(widget),GTK_DIALOG_MODAL,
    GTK_MESSAGE_QUESTION,GTK_BUTTONS_NONE,"Arrêter l’enregistrement ?");
  gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
    "La capture sera vérifiée avant la fermeture de cette fenêtre.");
  gtk_dialog_add_buttons(GTK_DIALOG(dialog),"Poursuivre",GTK_RESPONSE_CANCEL,
                        "Arrêter et enregistrer",GTK_RESPONSE_ACCEPT,NULL);
  if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT) {
    r->close_requested=TRUE;rx_recorder_stop(NULL,r);
  }
  gtk_widget_destroy(dialog);return TRUE;
}
static void rx_recorder_destroy(GtkWidget *widget,gpointer data) {
  (void)widget;RxRecorder *r=data;
  r->alive=FALSE;
  if(r->ticker){g_source_remove(r->ticker);r->ticker=0;}
  if(r->proc&&!r->stop_requested){r->stop_requested=TRUE;g_subprocess_send_signal(r->proc,SIGINT);}
}
static void rx_recorder_choose(GtkButton *unused,gpointer data) {
  (void)unused;RxRecorder *r=data;
  GtkWidget *dlg=gtk_file_chooser_dialog_new("Dossier des enregistrements",GTK_WINDOW(r->win),
    GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,"Annuler",GTK_RESPONSE_CANCEL,"Choisir",GTK_RESPONSE_ACCEPT,NULL);
  gtk_file_chooser_set_local_only(GTK_FILE_CHOOSER(dlg),TRUE);
  gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg),r->folder);
  if(gtk_dialog_run(GTK_DIALOG(dlg))==GTK_RESPONSE_ACCEPT) {
    char *picked=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if(picked&&g_file_test(picked,G_FILE_TEST_IS_DIR)) {
      g_free(r->folder);r->folder=picked;
      pref_set("desktop-recorder-folder",picked);
      gtk_label_set_text(GTK_LABEL(r->folder_text),picked);
    } else g_free(picked);
  }
  gtk_widget_destroy(dlg);
}
static void rx_recorder_open(GtkButton *unused,gpointer data) {
  (void)unused;RxRecorder *r=data;
  if(!r->last)return;
  GtkWidget *toplevel=gtk_widget_get_toplevel(r->win);
  char *uri=g_filename_to_uri(r->last,NULL,NULL);
  if(uri){gtk_show_uri_on_window(GTK_WINDOW(toplevel),uri,GDK_CURRENT_TIME,NULL);g_free(uri);}
}
static void rx_app_recorder(void) {
  app_window("Enregistreur d’écran",780,490);rx_utility_style(window);
  static gboolean styled;
  if(!styled) {
    GtkCssProvider *p=gtk_css_provider_new();
    gtk_css_provider_load_from_data(p,
      ".rx-recorder-timer {font-size:38px;font-weight:800;}"
      ".rx-utility label.rx-recorder-live {color:#dc685f;font-weight:800;}"
      ".rx-recorder-summary {padding:16px;}",-1,NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(p),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+18);
    g_object_unref(p);styled=TRUE;
  }
  RxRecorder *r=g_new0(RxRecorder,1);r->win=window;r->alive=TRUE;r->refs=1;
  r->folder=pref_string("desktop-recorder-folder","");
  if(!g_path_is_absolute(r->folder)||!g_file_test(r->folder,G_FILE_TEST_IS_DIR)){
    g_free(r->folder);r->folder=rx_recorder_default_folder();
  }
  GtkWidget *layout=box(0,0),*main=box(1,13),*side=box(1,11);
  rx_utility_class(main,"rx-util-content");rx_utility_class(side,"rx-util-side");
  gtk_widget_set_size_request(side,210,-1);
  gtk_box_pack_start(GTK_BOX(layout),main,TRUE,TRUE,0);
  gtk_box_pack_end(GTK_BOX(layout),side,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(main),rx_recorder_label("Capture d’écran vidéo","rx-util-title"),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(main),rx_recorder_label("L’enregistrement ne démarre qu’après ton clic.","rx-util-muted"),FALSE,FALSE,0);
  GtkWidget *status=box(1,7);rx_utility_class(status,"rx-util-panel");rx_utility_class(status,"rx-recorder-summary");
  r->state=rx_recorder_label("Prêt à enregistrer",NULL);
  r->clock=rx_recorder_label("00:00:00","rx-recorder-timer");
  r->details=rx_recorder_label("L’écran entier sera capturé en MP4, sans son.","rx-util-muted");
  gtk_box_pack_start(GTK_BOX(status),r->state,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(status),r->clock,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(status),r->details,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(main),status,FALSE,FALSE,0);
  GtkWidget *actions=box(0,8);
  r->start=gtk_button_new_with_label("Démarrer");rx_utility_class(r->start,"rx-util-accent");
  r->finish=gtk_button_new_with_label("Arrêter et enregistrer");
  g_signal_connect(r->start,"clicked",G_CALLBACK(rx_recorder_start),r);
  g_signal_connect(r->finish,"clicked",G_CALLBACK(rx_recorder_stop),r);
  gtk_box_pack_start(GTK_BOX(actions),r->start,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(actions),r->finish,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(main),actions,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),rx_recorder_label("Sortie",NULL),FALSE,FALSE,0);
  r->folder_text=rx_recorder_label(r->folder,"rx-util-muted");
  gtk_label_set_max_width_chars(GTK_LABEL(r->folder_text),28);
  gtk_box_pack_start(GTK_BOX(side),r->folder_text,FALSE,FALSE,0);
  r->folder_button=gtk_button_new_with_label("Changer de dossier…");
  g_signal_connect(r->folder_button,"clicked",G_CALLBACK(rx_recorder_choose),r);
  gtk_box_pack_start(GTK_BOX(side),r->folder_button,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(side),rx_recorder_label("Micro et son désactivés","rx-util-muted"),FALSE,FALSE,0);
  r->show_file=gtk_button_new_with_label("Ouvrir la dernière capture");
  g_signal_connect(r->show_file,"clicked",G_CALLBACK(rx_recorder_open),r);
  gtk_box_pack_start(GTK_BOX(side),r->show_file,FALSE,FALSE,0);
  gtk_container_add(GTK_CONTAINER(window),layout);
  g_object_set_data_full(G_OBJECT(window),"rx-recorder",r,rx_recorder_unref);
  g_signal_connect(window,"delete-event",G_CALLBACK(rx_recorder_delete),r);
  g_signal_connect(window,"destroy",G_CALLBACK(rx_recorder_destroy),r);
  rx_recorder_controls(r);
}
#endif
