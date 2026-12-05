/* Ruxen Store: the privileged bridge accepts signed RPK archives only. */
typedef struct {const char *name,*id,*category,*icon,*publisher,*description;} StoreApp;
static const StoreApp store_catalog[]={
 {"Firefox","org.mozilla.firefox","Internet","firefox","Mozilla","Naviguez librement sur le Web."},
 {"Thunderbird","org.mozilla.Thunderbird","Internet","thunderbird","Mozilla","Courriels, agendas et contacts réunis."},
 {"GIMP","org.gimp.GIMP","Création","gimp","Projet GIMP","Retouchez vos photos et composez vos images."},
 {"Inkscape","org.inkscape.Inkscape","Création","inkscape","Projet Inkscape","Dessinez des illustrations vectorielles."},
 {"Krita","org.kde.krita","Création","krita","KDE","Peignez et illustrez avec des outils professionnels."},
 {"Blender","org.blender.Blender","Création","blender","Blender Foundation","Modélisez et animez vos univers en 3D."},
 {"Kdenlive","org.kde.kdenlive","Vidéo et audio","org.kde.kdenlive","KDE","Montez vos films sur plusieurs pistes."},
 {"Shotcut","org.shotcut.Shotcut","Vidéo et audio","shotcut","Meltytech","Un montage vidéo accessible et complet."},
 {"OBS Studio","com.obsproject.Studio","Vidéo et audio","com.obsproject.Studio","Projet OBS","Enregistrez et diffusez votre écran en direct."},
 {"VLC","org.videolan.VLC","Vidéo et audio","vlc","VideoLAN","Lisez vos vidéos et musiques."},
 {"Audacity","org.audacityteam.Audacity","Vidéo et audio","audacity","Audacity Team","Enregistrez et éditez le son."},
 {"LibreOffice","org.libreoffice.LibreOffice","Bureautique","libreoffice","The Document Foundation","Documents, tableaux et présentations."},
 {"ONLYOFFICE","org.onlyoffice.desktopeditors","Bureautique","onlyoffice-desktopeditors","Ascensio System","Travaillez sur vos documents bureautiques."},
 {"Visual Studio Code","com.visualstudio.code","Développement","code","Microsoft","Un éditeur de code extensible."},
 {"Discord","com.discordapp.Discord","Internet","discord","Discord","Retrouvez vos communautés en texte et en voix."},
 {"Telegram","org.telegram.desktop","Internet","telegram","Telegram","Une messagerie synchronisée sur vos appareils."},
 {"Signal","org.signal.Signal","Internet","signal-desktop","Signal Foundation","Échangez des messages privés."},
 {"Spotify","com.spotify.Client","Vidéo et audio","spotify","Spotify","Écoutez vos albums et podcasts."},
 {"Steam","com.valvesoftware.Steam","Jeux","steam","Valve","Retrouvez votre bibliothèque de jeux."},
 {"Bottles","com.usebottles.bottles","Jeux","com.usebottles.bottles","Bottles","Gérez des environnements pour applications Windows."},
 {"Obsidian","md.obsidian.Obsidian","Bureautique","obsidian","Obsidian","Reliez vos idées dans des notes Markdown."},
 {"Zotero","org.zotero.Zotero","Bureautique","zotero","Corporation for Digital Scholarship","Organisez vos références et bibliographies."},
 {"KeePassXC","org.keepassxc.KeePassXC","Utilitaires","keepassxc","KeePassXC Team","Conservez vos mots de passe dans un coffre local."},
 {"Transmission","com.transmissionbt.Transmission","Internet","transmission","Projet Transmission","Téléchargez et partagez par BitTorrent."},
 {"FileZilla","org.filezillaproject.Filezilla","Internet","filezilla","Projet FileZilla","Transférez vos fichiers par FTP et SFTP."},
 {"HandBrake","fr.handbrake.ghb","Vidéo et audio","fr.handbrake.ghb","HandBrake Team","Convertissez et compressez vos vidéos."},
 {"Calibre","com.calibre_ebook.calibre","Bureautique","calibre","Projet calibre","Gérez votre bibliothèque de livres numériques."},
 {"darktable","org.darktable.Darktable","Création","darktable","Projet darktable","Développez et classez vos photos RAW."},
 {"OpenTTD","org.openttd.OpenTTD","Jeux","openttd","Projet OpenTTD","Construisez votre réseau de transport."},
 {"SuperTuxKart","net.supertuxkart.SuperTuxKart","Jeux","supertuxkart","SuperTuxKart Team","Des courses de kart pour tous."},
 {"Déjà Dup","org.gnome.DejaDup","Utilitaires","org.gnome.DejaDup","GNOME","Sauvegardez vos fichiers personnels."},
 {"Flatseal","com.github.tchx84.Flatseal","Utilitaires","com.github.tchx84.Flatseal","Projet Flatseal","Contrôlez les permissions de vos applications."},
 {"Outils de développement","ruxen-dev","Développement","applications-development","Ruxen","Compilateurs et outils de développement Ruxen."}};
static GtkWidget *store_status,*store_results,*store_search,*store_progress,*store_category;
static gboolean store_busy;
static char *store_installed;
static GtkWidget *store_stack,*store_detail,*store_featured;
static GPtrArray *store_remote;
static gboolean store_percent;
static GString *store_output;
static GPid store_pid;
static GIOChannel *store_stdout_channel,*store_stderr_channel;
static guint store_stdout_watch,store_stderr_watch;
static guint store_pulse_id;
static int store_mode;
static gboolean store_valid_id(const char *id){if(!id||!strchr(id,'.')||strlen(id)>180)return FALSE;for(const char *p=id;*p;p++)if(!g_ascii_isalnum(*p)&&*p!='.'&&*p!='_'&&*p!='-')return FALSE;return TRUE;}
static gboolean store_has(const char *id){if(!store_installed)return FALSE;char *needle=g_strdup_printf("\n%s\n",id);gboolean found=strstr(store_installed,needle)!=NULL;g_free(needle);return found;}
static gboolean store_pulse(gpointer unused){(void)unused;if(!store_busy)return G_SOURCE_REMOVE;if(store_percent)return G_SOURCE_CONTINUE;gtk_progress_bar_pulse(GTK_PROGRESS_BAR(store_progress));return G_SOURCE_CONTINUE;}
static void store_command(const char *const *argv,int mode);
static void store_refresh(void);
static void store_action(GtkButton *button,gpointer id_ptr){const char *id=id_ptr;if(store_busy)return;if(g_str_has_prefix(id,"rpk:")){const char *name=id+4;const char *args[]={"/usr/bin/ruxen-admin","rpk-remove",name,NULL};store_command(args,1);return;}if(!strcmp(id,"ruxen-dev")){if(g_file_test("/usr/share/ruxen/installed/ruxen-dev.manifest",G_FILE_TEST_EXISTS)){const char *args[]={"/usr/bin/ruxen-admin","rpk-remove","ruxen-dev",NULL};store_command(args,1);}else{const char *archive="/usr/share/ruxen/packages/ruxen-dev.rpk";char *sig=g_strconcat(archive,".sig",NULL);const char *args[]={"/usr/bin/ruxen-admin","rpk-install",archive,sig,NULL};store_command(args,1);g_free(sig);}return;}if(!store_valid_id(id))return;const char *args_install[]={"/usr/bin/flatpak","install","--user","-y","--noninteractive","flathub",id,NULL};const char *args_remove[]={"/usr/bin/flatpak","uninstall","--user","-y","--noninteractive",id,NULL};store_command(store_has(id)?args_remove:args_install,1);(void)button;}

static void store_class(GtkWidget *w,const char *c){gtk_style_context_add_class(gtk_widget_get_style_context(w),c);}
static void store_empty(GtkWidget *w){GList *children=gtk_container_get_children(GTK_CONTAINER(w));for(GList *i=children;i;i=i->next)gtk_widget_destroy(i->data);g_list_free(children);}
static gboolean store_is_installed(const char *id){return g_str_has_prefix(id,"rpk:")||(!strcmp(id,"ruxen-dev")?g_file_test("/usr/share/ruxen/installed/ruxen-dev.manifest",G_FILE_TEST_EXISTS):store_has(id));}
static GtkWidget *store_logo(const StoreApp *a,int size){/* Logo Flathub embarqué (scripts/fetch-store-icons.sh), sinon thème. */{char *png=g_strdup_printf("/usr/share/ruxen/store-icons/%s.png",a->id);GdkPixbuf *pb=gdk_pixbuf_new_from_file_at_scale(png,size,size,TRUE,NULL);g_free(png);if(pb){GtkWidget *im=gtk_image_new_from_pixbuf(pb);g_object_unref(pb);return im;}}GtkIconTheme *theme=gtk_icon_theme_get_default();const char *names[]={a->icon,a->id,NULL};const char *chosen=NULL;for(int i=0;i<2;i++)if(names[i]&&gtk_icon_theme_has_icon(theme,names[i])){chosen=names[i];break;}if(!chosen){cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,size,size);cairo_t *cr=cairo_create(surface);double r=size*.22;cairo_new_sub_path(cr);cairo_arc(cr,size-r,r,r,-G_PI/2,0);cairo_arc(cr,size-r,size-r,r,0,G_PI/2);cairo_arc(cr,r,size-r,r,G_PI/2,G_PI);cairo_arc(cr,r,r,r,G_PI,3*G_PI/2);cairo_close_path(cr);cairo_set_source_rgb(cr,.89,.61,.18);cairo_fill(cr);cairo_set_source_rgb(cr,.08,.09,.12);double u=size*.18;for(int y=0;y<2;y++)for(int x=0;x<2;x++){cairo_rectangle(cr,size*.25+x*size*.30,size*.25+y*size*.30,u,u);cairo_fill(cr);}cairo_destroy(cr);GtkWidget *im=gtk_image_new_from_surface(surface);cairo_surface_destroy(surface);return im;}GtkWidget *im=gtk_image_new_from_icon_name(chosen,GTK_ICON_SIZE_DIALOG);gtk_image_set_pixel_size(GTK_IMAGE(im),size);return im;}
static void store_launch(GtkButton *b,gpointer data){(void)b;if(store_busy)return;const char *args[]={"/usr/bin/flatpak","run",data,NULL};GError *e=NULL;if(!g_spawn_async(NULL,(char**)args,NULL,0,NULL,NULL,NULL,&e)){gtk_label_set_text(GTK_LABEL(store_status),e->message);g_error_free(e);}}
static void store_free_data(gpointer data,GClosure *closure){(void)closure;g_free(data);}
static GtkWidget *store_actions(const StoreApp *a){GtkWidget *bar=box(0,6);gboolean installed=store_is_installed(a->id);if(installed&&store_valid_id(a->id)){GtkWidget *open=gtk_button_new_with_label("Ouvrir");g_signal_connect_data(open,"clicked",G_CALLBACK(store_launch),g_strdup(a->id),store_free_data,0);gtk_box_pack_start(GTK_BOX(bar),open,FALSE,FALSE,0);}GtkWidget *act=gtk_button_new_with_label(installed?"Désinstaller":"Installer");store_class(act,"store-action");g_signal_connect_data(act,"clicked",G_CALLBACK(store_action),g_strdup(a->id),store_free_data,0);gtk_box_pack_start(GTK_BOX(bar),act,FALSE,FALSE,0);return bar;}
static const StoreApp *store_find(const char *id){for(guint i=0;i<G_N_ELEMENTS(store_catalog);i++)if(!strcmp(id,store_catalog[i].id))return &store_catalog[i];if(store_remote)for(guint i=0;i<store_remote->len;i++){StoreApp *a=g_ptr_array_index(store_remote,i);if(!strcmp(id,a->id))return a;}return NULL;}
static void store_back(GtkButton *b,gpointer data){(void)b;(void)data;gtk_stack_set_visible_child_name(GTK_STACK(store_stack),"catalogue");}
static void store_show_detail(const char *id){const StoreApp *a=store_find(id);StoreApp fallback={id,id,"Paquet Ruxen","package-x-generic","Ruxen","Paquet Ruxen signé installé localement."};if(!a)a=&fallback;store_empty(store_detail);GtkWidget *back=gtk_button_new_with_label("← Retour au catalogue");g_signal_connect(back,"clicked",G_CALLBACK(store_back),NULL);gtk_box_pack_start(GTK_BOX(store_detail),back,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(store_detail),store_logo(a,96),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(store_detail),heading(a->name,a->publisher),FALSE,FALSE,0);GtkWidget *desc=label(a->description,"store-description");gtk_label_set_line_wrap(GTK_LABEL(desc),TRUE);gtk_box_pack_start(GTK_BOX(store_detail),desc,FALSE,FALSE,0);char *meta=g_strdup_printf("%s · Flathub / %s\nTaille : non renseignée dans ce catalogue.\nLa disponibilité dépend de l’architecture et des permissions demandées.",a->category,a->id);GtkWidget *m=label(meta,"muted");g_free(meta);gtk_label_set_line_wrap(GTK_LABEL(m),TRUE);gtk_box_pack_start(GTK_BOX(store_detail),m,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(store_detail),store_actions(a),FALSE,FALSE,0);gtk_widget_show_all(store_detail);gtk_stack_set_visible_child_name(GTK_STACK(store_stack),"detail");}
static void store_detail_click(GtkButton *b,gpointer id){(void)b;store_show_detail(id);}
static void store_row(const char *name,const char *id,const char *category){const StoreApp *a=store_find(id);StoreApp fallback={name,id,category,id,"Flathub","Application du catalogue Flathub."};if(!a)a=&fallback;GtkWidget *card=box(1,10),*info=gtk_button_new(),*body=box(1,7);store_class(card,"store-card");store_class(info,"store-info");gtk_widget_set_size_request(card,240,-1);gtk_container_add(GTK_CONTAINER(info),body);gtk_box_pack_start(GTK_BOX(body),store_logo(a,48),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(body),label(a->name,"row-title"),FALSE,FALSE,0);GtkWidget *summary=label(a->description,"muted");gtk_label_set_ellipsize(GTK_LABEL(summary),PANGO_ELLIPSIZE_END);gtk_label_set_max_width_chars(GTK_LABEL(summary),28);gtk_box_pack_start(GTK_BOX(body),summary,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(body),label(a->category,"muted"),FALSE,FALSE,0);g_signal_connect_data(info,"clicked",G_CALLBACK(store_detail_click),g_strdup(id),store_free_data,0);gtk_box_pack_start(GTK_BOX(card),info,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(card),store_actions(a),FALSE,FALSE,0);gtk_flow_box_insert(GTK_FLOW_BOX(store_results),card,-1);gtk_widget_show_all(card);}
static gboolean store_match(const StoreApp *a,const char *category,const char *query){if(category&&strcmp(category,"Toutes")&&strcmp(category,a->category))return FALSE;char *text=g_strjoin(" ",a->name,a->id,a->description,NULL),*hay=g_utf8_casefold(text,-1),*needle=g_utf8_casefold(query,-1);gboolean match=strstr(hay,needle)!=NULL;g_free(text);g_free(hay);g_free(needle);return match;}
static void store_open_studio(GtkButton *button,gpointer path){
 (void)button;
 if(store_busy)return;
 const char *args[]={path,NULL};
 GError *error=NULL;
 if(!g_spawn_async(NULL,(char**)args,NULL,0,NULL,NULL,NULL,&error)){
  gtk_label_set_text(GTK_LABEL(store_status),error->message);g_error_free(error);
 }
}
static void store_render_studio(const char *category,const char *query){
 if(!category||strcmp(category,"Studio"))return;
 static const struct {const char *name,*slug,*binary;} apps[]={
  {"Écrire","ecrire","/usr/lib/ruxen/apps/Écrire.rxapp/bin/ruxen-ecrire"},
  {"Calculer","calculer","/usr/lib/ruxen/apps/Calculer.rxapp/bin/ruxen-calculer"},
  {"Présenter","presenter","/usr/lib/ruxen/apps/Presenter.rxapp/bin/ruxen-presenter"},
  {"Documents PDF","documents-pdf","/usr/lib/ruxen/apps/DocumentsPDF.rxapp/bin/ruxen-documents-pdf"},
  {"Volumes","volumes","/usr/lib/ruxen/apps/Volumes.rxapp/bin/ruxen-volumes"},
  {"Mise en page","mise-en-page",NULL},{"Maquettes","maquettes",NULL},
  {"Courrier","courrier",NULL},{"Animation","animation",NULL},{"Effets","effets",NULL},
  {"Montage Studio","montage",NULL},{"Retouche","retouche",NULL},{"Lumière","lumiere",NULL},
  {"Studio audio","audio",NULL},{"Dessin","dessin",NULL},{"Textures","textures",NULL},
  {"Matières","matieres",NULL},{"Plans","plans",NULL},{"Atelier","atelier",NULL}
 };
 for(guint i=0;i<G_N_ELEMENTS(apps);i++){
  StoreApp entry={apps[i].name,apps[i].slug,"Studio","application-x-executable","Ruxen Studio",""};
  if(!store_match(&entry,category,query))continue;
  GtkWidget *card=box(1,8);
  store_class(card,"store-card");
  gtk_box_pack_start(GTK_BOX(card),label(apps[i].name,"row-title"),FALSE,FALSE,0);
  char *path=apps[i].binary?g_strdup(apps[i].binary):
    g_strdup_printf("/usr/lib/ruxen/apps/Ruxen-%s.rxapp/bin/ruxen-%s",apps[i].slug,apps[i].slug);
  if(g_file_test(path,G_FILE_TEST_IS_EXECUTABLE)){
   GtkWidget *open=gtk_button_new_with_label("Ouvrir");
   g_signal_connect_data(open,"clicked",G_CALLBACK(store_open_studio),path,store_free_data,0);
   gtk_box_pack_start(GTK_BOX(card),open,FALSE,FALSE,0);
  }else{
   g_free(path);
   gtk_box_pack_start(GTK_BOX(card),label("Pas encore dans cette version","muted"),FALSE,FALSE,0);
  }
  gtk_flow_box_insert(GTK_FLOW_BOX(store_results),card,-1);
  gtk_widget_show_all(card);
 }
}
static void store_render(void){if(!store_results)return;store_empty(store_results);char *category=gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(store_category));const char *query=gtk_entry_get_text(GTK_ENTRY(store_search));store_render_studio(category,query);gtk_widget_set_visible(store_featured,!*query&&(!category||!strcmp(category,"Toutes")));for(guint i=0;i<G_N_ELEMENTS(store_catalog);i++){const StoreApp *a=&store_catalog[i];if(store_match(a,category,query))store_row(a->name,a->id,a->category);}if(store_remote)for(guint i=0;i<store_remote->len;i++){StoreApp *a=g_ptr_array_index(store_remote,i);gboolean duplicate=FALSE;for(guint j=0;j<G_N_ELEMENTS(store_catalog);j++)if(!strcmp(a->id,store_catalog[j].id))duplicate=TRUE;if(!duplicate&&store_match(a,category,query))store_row(a->name,a->id,a->category);}GDir *dir=g_dir_open("/usr/share/ruxen/installed",0,NULL);if(dir){const char *name;while((name=g_dir_read_name(dir)))if(g_str_has_suffix(name,".manifest")){char *base=g_strndup(name,strlen(name)-9);if(strcmp(base,"ruxen-runtime")&&strcmp(base,"ruxen-applications")&&strcmp(base,"ruxen-desktop")&&strcmp(base,"ruxen-dev")&&(!category||!strcmp(category,"Toutes"))&&(!*query||strstr(base,query))){char *id=g_strconcat("rpk:",base,NULL);store_row(base,id,"Paquet Ruxen");g_free(id);}g_free(base);}g_dir_close(dir);}g_free(category);}
static void store_remote_free(gpointer data){StoreApp *a=data;g_free((gpointer)a->name);g_free((gpointer)a->id);g_free((gpointer)a->description);g_free(a);}
static gboolean store_read(GIOChannel *channel,GIOCondition condition,gpointer unused){(void)unused;char buffer[2048];gsize n=0;GError *error=NULL;GIOStatus status;do{status=g_io_channel_read_chars(channel,buffer,sizeof buffer,&n,&error);if(n&&store_output->len<1048576){g_string_append_len(store_output,buffer,n);/* Flatpak can emit progress with carriage returns and ANSI sequences. */
if(store_mode==1){const char *start=store_output->str+(store_output->len>4096?store_output->len-4096:0);for(const char *p=start;*p;p++)if(*p=='%'){const char *q=p;while(q>start&&g_ascii_isdigit(q[-1]))q--;if(q<p){int percent=atoi(q);if(percent>=0&&percent<=100){store_percent=TRUE;gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(store_progress),percent/100.0);char text[16];g_snprintf(text,sizeof text,"%d %%",percent);gtk_progress_bar_set_text(GTK_PROGRESS_BAR(store_progress),text);}}}}}}while(status==G_IO_STATUS_NORMAL&&n);if(error)g_error_free(error);gboolean keep=!(condition&(G_IO_HUP|G_IO_ERR|G_IO_NVAL))&&status!=G_IO_STATUS_EOF;if(!keep){if(channel==store_stdout_channel)store_stdout_watch=0;if(channel==store_stderr_channel)store_stderr_watch=0;}return keep;}
static void store_child(GPid pid,gint status,gpointer unused){(void)unused;if(store_stdout_watch){g_source_remove(store_stdout_watch);store_stdout_watch=0;}if(store_stderr_watch){g_source_remove(store_stderr_watch);store_stderr_watch=0;}if(store_stdout_channel){store_read(store_stdout_channel,0,NULL);g_io_channel_unref(store_stdout_channel);store_stdout_channel=NULL;}if(store_stderr_channel){store_read(store_stderr_channel,0,NULL);g_io_channel_unref(store_stderr_channel);store_stderr_channel=NULL;}g_spawn_close_pid(pid);store_pid=0;store_busy=FALSE;if(store_pulse_id){g_source_remove(store_pulse_id);store_pulse_id=0;}gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(store_progress),0);gtk_widget_hide(store_progress);gboolean ok=g_spawn_check_wait_status(status,NULL);if(store_mode==2&&ok){g_free(store_installed);store_installed=g_strconcat("\n",store_output->str,"\n",NULL);store_render();}else if(store_mode==3&&ok){char **lines=g_strsplit(store_output->str,"\n",-1);if(store_remote)g_ptr_array_set_size(store_remote,0);else store_remote=g_ptr_array_new_with_free_func(store_remote_free);for(int i=0;lines[i];i++){char **fields=g_strsplit(lines[i],"\t",3);if(fields[0]&&store_valid_id(fields[0])&&fields[1]){StoreApp *a=g_new0(StoreApp,1);a->id=g_strdup(fields[0]);a->name=g_strdup(fields[1]);a->description=g_strdup(fields[2]?fields[2]:"Application Flathub");a->category="Flathub";a->icon=a->id;a->publisher="Éditeur : consulter Flathub";g_ptr_array_add(store_remote,a);}g_strfreev(fields);}g_strfreev(lines);store_render();}else if(store_mode==1){store_render();if(!ok){GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,"L’opération a échoué");gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),"%s",store_output->len?store_output->str:"Consultez la configuration Flathub.");gtk_dialog_run(GTK_DIALOG(dialog));gtk_widget_destroy(dialog);}gtk_stack_set_visible_child_name(GTK_STACK(store_stack),"catalogue");}gtk_label_set_text(GTK_LABEL(store_status),ok?(store_mode==1?"Opération terminée.":"Catalogue actualisé."):store_output->len?store_output->str:"Opération impossible.");g_string_free(store_output,TRUE);store_output=NULL;if(store_mode==1)store_refresh();}
static void store_command(const char *const *argv,int mode){if(store_busy)return;GError *error=NULL;gint out=-1,err=-1;if(!g_spawn_async_with_pipes(NULL,(char**)argv,NULL,G_SPAWN_DO_NOT_REAP_CHILD,NULL,NULL,&store_pid,NULL,&out,&err,&error)){gtk_label_set_text(GTK_LABEL(store_status),error->message);g_error_free(error);return;}store_busy=TRUE;store_percent=FALSE;gtk_progress_bar_set_text(GTK_PROGRESS_BAR(store_progress),"En cours…");store_mode=mode;store_output=g_string_new(NULL);store_stdout_channel=g_io_channel_unix_new(out);store_stderr_channel=g_io_channel_unix_new(err);g_io_channel_set_close_on_unref(store_stdout_channel,TRUE);g_io_channel_set_close_on_unref(store_stderr_channel,TRUE);g_io_channel_set_encoding(store_stdout_channel,NULL,NULL);g_io_channel_set_encoding(store_stderr_channel,NULL,NULL);g_io_channel_set_flags(store_stdout_channel,G_IO_FLAG_NONBLOCK,NULL);g_io_channel_set_flags(store_stderr_channel,G_IO_FLAG_NONBLOCK,NULL);store_stdout_watch=g_io_add_watch(store_stdout_channel,G_IO_IN|G_IO_HUP|G_IO_ERR,store_read,NULL);store_stderr_watch=g_io_add_watch(store_stderr_channel,G_IO_IN|G_IO_HUP|G_IO_ERR,store_read,NULL);g_child_watch_add(store_pid,store_child,NULL);gtk_widget_show(store_progress);store_pulse_id=g_timeout_add(120,store_pulse,NULL);gtk_label_set_text(GTK_LABEL(store_status),"Opération en cours…");}
static void store_refresh(void){const char *args[]={"/usr/bin/flatpak","list","--user","--app","--columns=application",NULL};store_command(args,2);}
static void store_search_remote(GtkEntry *entry,gpointer unused){(void)unused;const char *q=gtk_entry_get_text(entry);if(!*q)return;const char *args[]={"/usr/bin/flatpak","search","--columns=application,name,description",q,NULL};store_command(args,3);}
static void store_filter(GtkWidget *widget,gpointer unused){(void)widget;(void)unused;store_render();}
static void store_flathub(GtkButton *button,gpointer unused){(void)button;(void)unused;const char *args[]={"/usr/bin/ruxen-flathub-setup",NULL};store_command(args,1);}
static void store_open_rpk(GtkButton *button,gpointer unused){(void)button;(void)unused;GtkWidget *dialog=gtk_file_chooser_dialog_new("Installer un paquet signé",GTK_WINDOW(window),GTK_FILE_CHOOSER_ACTION_OPEN,"Annuler",GTK_RESPONSE_CANCEL,"Installer",GTK_RESPONSE_ACCEPT,NULL);GtkFileFilter *filter=gtk_file_filter_new();gtk_file_filter_add_pattern(filter,"*.rpk");gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog),filter);if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT){char *path=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));char *sig=g_strconcat(path,".sig",NULL);if(!g_str_has_prefix(path,"/data/")||!g_file_test(sig,G_FILE_TEST_IS_REGULAR))gtk_label_set_text(GTK_LABEL(store_status),"Placez le paquet et sa signature .sig dans /data.");else{const char *args[]={"/usr/bin/ruxen-admin","rpk-install",path,sig,NULL};store_command(args,1);}g_free(sig);g_free(path);}gtk_widget_destroy(dialog);}

static const char store_css[]=
".ruxen-store {background:#f7f5f0;color:#14161f;padding:22px;}"
".ruxen-store .store-content {padding:4px;}"
".ruxen-store .store-card {background:#fff;border-radius:12px;padding:14px;box-shadow:0 0 0 1px rgba(20,22,31,.06);}"
".ruxen-store .store-info {background:transparent;border:0;box-shadow:none;padding:0;color:#14161f;}"
".ruxen-store button {border-radius:10px;border:1px solid #e4e1d9;padding:8px 12px;}"
".ruxen-store .store-action {background:#e39b2d;color:#14161f;}"
".ruxen-store .store-featured {background:#fbfaf7;border-radius:12px;padding:18px;}"
".ruxen-store flowboxchild {padding:7px;background:transparent;}"
".ruxen-store .store-detail {padding:20px;}"
".ruxen-store .muted {color:#656671;}";
static void store_chip(GtkButton *b,gpointer index){(void)b;gtk_combo_box_set_active(GTK_COMBO_BOX(store_category),GPOINTER_TO_INT(index));}
static void store(void){
 app_window("Boutique",1040,740);
 GtkCssProvider *css=gtk_css_provider_new();gtk_css_provider_load_from_data(css,store_css,-1,NULL);gtk_style_context_add_provider_for_screen(gtk_widget_get_screen(window),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+1);g_object_unref(css);
 GtkWidget *outer=box(1,12),*actions=box(0,8);store_class(outer,"ruxen-store");gtk_container_add(GTK_CONTAINER(window),outer);
 gtk_box_pack_start(GTK_BOX(outer),heading("Boutique Ruxen","Des applications pour toutes vos idées"),FALSE,FALSE,0);
 GtkWidget *connect=button("Activer Flathub",NULL),*rpk=button("Installer un .rpk…",NULL);g_signal_connect(connect,"clicked",G_CALLBACK(store_flathub),NULL);g_signal_connect(rpk,"clicked",G_CALLBACK(store_open_rpk),NULL);gtk_box_pack_start(GTK_BOX(actions),connect,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(actions),rpk,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(outer),actions,FALSE,FALSE,0);
 store_search=gtk_search_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(store_search),"Rechercher une application · Entrée pour rechercher sur Flathub");g_signal_connect(store_search,"changed",G_CALLBACK(store_filter),NULL);g_signal_connect(store_search,"activate",G_CALLBACK(store_search_remote),NULL);gtk_box_pack_start(GTK_BOX(outer),store_search,FALSE,FALSE,0);
 store_category=gtk_combo_box_text_new();const char *cats[]={"Toutes","Studio","Internet","Bureautique","Création","Développement","Vidéo et audio","Jeux","Utilitaires"};for(guint i=0;i<G_N_ELEMENTS(cats);i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(store_category),cats[i]);gtk_combo_box_set_active(GTK_COMBO_BOX(store_category),0);g_signal_connect(store_category,"changed",G_CALLBACK(store_filter),NULL);GtkWidget *chips=gtk_flow_box_new();gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(chips),GTK_SELECTION_NONE);gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(chips),8);for(guint i=0;i<G_N_ELEMENTS(cats);i++){GtkWidget *chip=gtk_button_new_with_label(cats[i]);g_signal_connect(chip,"clicked",G_CALLBACK(store_chip),GINT_TO_POINTER(i));gtk_flow_box_insert(GTK_FLOW_BOX(chips),chip,-1);}gtk_box_pack_start(GTK_BOX(outer),chips,FALSE,FALSE,0);/* Hidden model for the category chips. */g_object_ref_sink(store_category);g_object_set_data_full(G_OBJECT(outer),"store-category-model",store_category,g_object_unref);
 store_stack=gtk_stack_new();gtk_stack_set_transition_type(GTK_STACK(store_stack),GTK_STACK_TRANSITION_TYPE_CROSSFADE);gtk_box_pack_start(GTK_BOX(outer),store_stack,TRUE,TRUE,0);
 GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL),*content=box(1,14);store_class(scroll,"page-scroll");store_class(content,"store-content");gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);gtk_container_add(GTK_CONTAINER(scroll),content);gtk_stack_add_named(GTK_STACK(store_stack),scroll,"catalogue");
 store_featured=box(1,10);store_class(store_featured,"store-featured");gtk_box_pack_start(GTK_BOX(store_featured),heading("À la une","Créez, naviguez, partagez"),FALSE,FALSE,0);GtkWidget *features=box(0,12);const int featured[]={0,2,6};for(guint i=0;i<G_N_ELEMENTS(featured);i++){const StoreApp *a=&store_catalog[featured[i]];GtkWidget *b=gtk_button_new(),*v=box(1,6);gtk_container_add(GTK_CONTAINER(b),v);gtk_box_pack_start(GTK_BOX(v),store_logo(a,40),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(v),label(a->name,"row-title"),FALSE,FALSE,0);g_signal_connect_data(b,"clicked",G_CALLBACK(store_detail_click),g_strdup(a->id),store_free_data,0);gtk_box_pack_start(GTK_BOX(features),b,TRUE,TRUE,0);}gtk_box_pack_start(GTK_BOX(store_featured),features,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(content),store_featured,FALSE,FALSE,0);
 store_results=gtk_flow_box_new();gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(store_results),GTK_SELECTION_NONE);gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(store_results),1);gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(store_results),3);gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(store_results),TRUE);gtk_widget_set_valign(store_results,GTK_ALIGN_START);gtk_box_pack_start(GTK_BOX(content),store_results,FALSE,FALSE,0);
 GtkWidget *detail_scroll=gtk_scrolled_window_new(NULL,NULL);store_class(detail_scroll,"page-scroll");store_detail=box(1,18);store_class(store_detail,"store-detail");gtk_container_add(GTK_CONTAINER(detail_scroll),store_detail);gtk_stack_add_named(GTK_STACK(store_stack),detail_scroll,"detail");
 store_progress=gtk_progress_bar_new();gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(store_progress),TRUE);gtk_widget_set_no_show_all(store_progress,TRUE);gtk_box_pack_start(GTK_BOX(outer),store_progress,FALSE,FALSE,0);store_status=label("Catalogue local · Internet requis pour Flathub", "muted");gtk_label_set_line_wrap(GTK_LABEL(store_status),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(store_status),100);gtk_label_set_ellipsize(GTK_LABEL(store_status),PANGO_ELLIPSIZE_END);gtk_box_pack_start(GTK_BOX(outer),store_status,FALSE,FALSE,0);store_render();store_refresh();
}
