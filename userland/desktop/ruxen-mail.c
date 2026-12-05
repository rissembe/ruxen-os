#define _GNU_SOURCE
#include <curl/curl.h>
#include <gmime/gmime.h>
#include <gtk/gtk.h>
#include <string.h>
static GtkWidget *window, *status, *list, *body;
static char *imap, *smtp, *email, *username, *password;
static gboolean busy;
typedef struct {
  GString *data;
  gsize offset;
  char *server, *user, *secret, *request, *recipient, *sender;
  gboolean send;
} Job;
static void job_free(gpointer data) {
  Job *j = data;
  if (j->secret) {
    explicit_bzero(j->secret, strlen(j->secret));
    g_free(j->secret);
  }
  if (j->data)
    g_string_free(j->data, TRUE);
  g_free(j->server);
  g_free(j->user);
  g_free(j->request);
  g_free(j->recipient);
  g_free(j->sender);
  g_free(j);
}
static size_t receive(char *data, size_t size, size_t n, void *opaque) {
  Job *j = opaque;
  gsize bytes = size * n;
  if (j->data->len + bytes > 10 * 1024 * 1024)
    return 0;
  g_string_append_len(j->data, data, bytes);
  return bytes;
}
static size_t upload(char *buffer, size_t size, size_t n, void *opaque) {
  Job *j = opaque;
  gsize bytes = MIN(size * n, j->data->len - j->offset);
  memcpy(buffer, j->data->str + j->offset, bytes);
  j->offset += bytes;
  return bytes;
}
static void worker(GTask *task, gpointer object, gpointer data,
                   GCancellable *cancel) {
  (void)object;
  (void)cancel;
  Job *j = data;
  CURL *c = curl_easy_init();
  if (!c) {
    g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED,
                            "Initialisation réseau impossible");
    return;
  }
  char *url = g_strdup_printf("%s://%s/%s", j->send ? "smtps" : "imaps",
                              j->server, j->send ? "" : "INBOX");
  curl_easy_setopt(c, CURLOPT_URL, url);
  curl_easy_setopt(c, CURLOPT_USERNAME, j->user);
  curl_easy_setopt(c, CURLOPT_PASSWORD, j->secret);
  curl_easy_setopt(c, CURLOPT_USE_SSL, (long)CURLUSESSL_ALL);
  curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
  curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
  curl_easy_setopt(c, CURLOPT_TIMEOUT, 40L);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, j->send ? "smtps" : "imaps");
  struct curl_slist *to = NULL;
  if (j->send) {
    to = curl_slist_append(to, j->recipient);
    curl_easy_setopt(c, CURLOPT_MAIL_FROM, j->sender);
    curl_easy_setopt(c, CURLOPT_MAIL_RCPT, to);
    curl_easy_setopt(c, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(c, CURLOPT_READFUNCTION, upload);
    curl_easy_setopt(c, CURLOPT_READDATA, j);
  } else {
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, j->request);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, j);
  }
  CURLcode code = curl_easy_perform(c);
  curl_slist_free_all(to);
  curl_easy_cleanup(c);
  g_free(url);
  if (code != CURLE_OK)
    g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s",
                            curl_easy_strerror(code));
  else
    g_task_return_boolean(task, TRUE);
}
static void show_text(const char *text) {
  char *valid = g_utf8_make_valid(text, -1);
  gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(body)), valid,
                           -1);
  g_free(valid);
}
static char *part_text(GMimeObject *object) {
  if (GMIME_IS_MULTIPART(object)) {
    GMimeMultipart *m = GMIME_MULTIPART(object);
    for (int i = 0; i < g_mime_multipart_get_count(m); i++) {
      char *v = part_text(g_mime_multipart_get_part(m, i));
      if (v && v[0])
        return v;
      g_free(v);
    }
    return NULL;
  }
  if (GMIME_IS_TEXT_PART(object) &&
      !g_ascii_strcasecmp(g_mime_content_type_get_media_subtype(
                              g_mime_object_get_content_type(object)),
                          "plain"))
    return g_mime_text_part_get_text(GMIME_TEXT_PART(object));
  return NULL;
}
static void message_read(Job *j) {
  char *data = j->data->str;
  gsize length = j->data->len;
  char *literal = strchr(data, '{');
  if (literal) {
    char *end = NULL;
    unsigned long n = strtoul(literal + 1, &end, 10);
    if (end && *end == '}' && end[1] == '\r' && end[2] == '\n' &&
        n <= length - (gsize)(end + 3 - data)) {
      data = end + 3;
      length = n;
    }
  }
  GMimeStream *stream = g_mime_stream_mem_new_with_buffer(data, length);
  GMimeParser *parser = g_mime_parser_new_with_stream(stream);
  GMimeMessage *message = g_mime_parser_construct_message(parser, NULL);
  if (message) {
    char *text = part_text(g_mime_message_get_mime_part(message));
    InternetAddressList *from = g_mime_message_get_from(message);
    char *sender = from ? internet_address_list_to_string(from, NULL, FALSE)
                        : g_strdup("");
    char *display = g_strdup_printf(
        "%s\nDe : %s\n\n%s",
        g_mime_message_get_subject(message)
            ? g_mime_message_get_subject(message)
            : "Sans objet",
        sender,
        text ? text
             : "Ce message ne contient pas de version texte. L’affichage HTML "
               "et les pièces jointes ne sont pas encore proposés.");
    show_text(display);
    g_free(display);
    g_free(sender);
    g_free(text);
    g_object_unref(message);
  } else
    show_text("Impossible de décoder ce message.");
  g_object_unref(parser);
  g_object_unref(stream);
}
static void start_job(Job *j);
static Job *make_job(const char *request) {
  Job *j = g_new0(Job, 1);
  j->data = g_string_new(NULL);
  j->server = g_strdup(imap);
  j->user = g_strdup(username);
  j->secret = g_strdup(password);
  j->request = g_strdup(request);
  return j;
}
static void message_selected(GtkListBox *box, GtkListBoxRow *row,
                             gpointer unused) {
  (void)box;
  (void)unused;
  if (!row || busy)
    return;
  const char *uid = g_object_get_data(G_OBJECT(row), "uid");
  char *request = g_strdup_printf("UID FETCH %s (BODY.PEEK[])", uid);
  start_job(make_job(request));
  g_free(request);
}
static void done(GObject *object, GAsyncResult *res, gpointer unused) {
  (void)object;
  (void)unused;
  GError *e = NULL;
  Job *j = g_task_get_task_data(G_TASK(res));
  busy = FALSE;
  if (!g_task_propagate_boolean(G_TASK(res), &e)) {
    gtk_label_set_text(GTK_LABEL(status), e->message);
    g_error_free(e);
    return;
  }
  if (j->send) {
    gtk_label_set_text(GTK_LABEL(status), "Message remis au serveur SMTP.");
    return;
  }
  if (g_str_has_prefix(j->request, "UID SEARCH")) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(list));
    for (GList *i = children; i; i = i->next)
      gtk_widget_destroy(i->data);
    g_list_free(children);
    char *search = strstr(j->data->str, "* SEARCH");
    int count = 0;
    if (search) {
      char *end = strchr(search, '\r');
      if (end)
        *end = 0;
      char **ids = g_strsplit(search + 8, " ", -1);
      int n = g_strv_length(ids);
      for (int i = n - 1; i >= 0 && count < 40; i--) {
        if (!ids[i][0])
          continue;
        gboolean number = TRUE;
        for (char *p = ids[i]; *p; p++)
          if (!g_ascii_isdigit(*p))
            number = FALSE;
        if (!number)
          continue;
        GtkWidget *row = gtk_list_box_row_new();
        char *name = g_strdup_printf("Message %s", ids[i]);
        GtkWidget *label = gtk_label_new(name);
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_widget_set_margin_top(label, 12);
        gtk_widget_set_margin_bottom(label, 12);
        gtk_container_add(GTK_CONTAINER(row), label);
        g_object_set_data_full(G_OBJECT(row), "uid", g_strdup(ids[i]), g_free);
        gtk_container_add(GTK_CONTAINER(list), row);
        g_free(name);
        count++;
      }
      g_strfreev(ids);
    }
    gtk_widget_show_all(list);
    char *text = g_strdup_printf("%d messages récents. Cliquez pour lire, sans "
                                 "charger de contenu distant.",
                                 count);
    gtk_label_set_text(GTK_LABEL(status), text);
    g_free(text);
  } else {
    message_read(j);
    gtk_label_set_text(
        GTK_LABEL(status),
        "Message chargé en texte. Aucun contenu externe exécuté.");
  }
}
static void start_job(Job *j) {
  if (busy) {
    job_free(j);
    return;
  }
  busy = TRUE;
  gtk_label_set_text(GTK_LABEL(status), "Connexion chiffrée au serveur…");
  GTask *task = g_task_new(NULL, NULL, done, NULL);
  g_task_set_task_data(task, j, job_free);
  g_task_run_in_thread(task, worker);
  g_object_unref(task);
}
static gboolean host_ok(const char *s) {
  if (!s[0] || strlen(s) > 253)
    return FALSE;
  for (; *s; s++)
    if (!g_ascii_isalnum(*s) && *s != '.' && *s != '-' && *s != ':')
      return FALSE;
  return TRUE;
}
static void configure(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  if (busy)
    return;
  GtkWidget *d = gtk_dialog_new_with_buttons(
                "Compte de messagerie", GTK_WINDOW(window), GTK_DIALOG_MODAL,
                "Annuler", GTK_RESPONSE_CANCEL, "Connecter",
                GTK_RESPONSE_ACCEPT, NULL),
            *content = gtk_dialog_get_content_area(GTK_DIALOG(d));
  gtk_container_set_border_width(GTK_CONTAINER(content), 18);
  const char *labels[] = {"Serveur IMAP sécurisé (port 993)",
                          "Serveur SMTP sécurisé (port 465)", "Adresse e-mail",
                          "Identifiant", "Mot de passe d’application"},
             *values[] = {imap ? imap : "", smtp ? smtp : "",
                          email ? email : "", username ? username : "", ""};
  GtkWidget *entries[5];
  for (int i = 0; i < 5; i++) {
    gtk_box_pack_start(GTK_BOX(content), gtk_label_new(labels[i]), FALSE, FALSE,
                       3);
    entries[i] = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(entries[i]), values[i]);
    if (i == 4)
      gtk_entry_set_visibility(GTK_ENTRY(entries[i]), FALSE);
    gtk_box_pack_start(GTK_BOX(content), entries[i], FALSE, FALSE, 4);
  }
  GtkWidget *note =
      gtk_label_new("Le mot de passe reste uniquement en mémoire pendant cette "
                    "session.\nUtilisez un mot de passe d’application si votre "
                    "fournisseur l’exige.");
  gtk_box_pack_start(GTK_BOX(content), note, FALSE, FALSE, 8);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const char *v[5];
    for (int i = 0; i < 5; i++)
      v[i] = gtk_entry_get_text(GTK_ENTRY(entries[i]));
    if (host_ok(v[0]) && host_ok(v[1]) && strchr(v[2], '@') &&
        !strchr(v[2], '\r') && !strchr(v[2], '\n') && v[3][0] && v[4][0]) {
      g_free(imap);
      g_free(smtp);
      g_free(email);
      g_free(username);
      if (password) {
        explicit_bzero(password, strlen(password));
        g_free(password);
      }
      imap = g_strdup(v[0]);
      smtp = g_strdup(v[1]);
      email = g_strdup(v[2]);
      username = g_strdup(v[3]);
      password = g_strdup(v[4]);
      GKeyFile *k = g_key_file_new();
      const char *keys[] = {"imap", "smtp", "email", "username"};
      for (int i = 0; i < 4; i++)
        g_key_file_set_string(k, "Mail", keys[i], v[i]);
      char *dir = g_build_filename(g_get_user_config_dir(), "ruxen", NULL);
      g_mkdir_with_parents(dir, 0700);
      char *path = g_build_filename(dir, "mail.ini", NULL),
           *data = g_key_file_to_data(k, NULL, NULL);
      g_file_set_contents(path, data, -1, NULL);
      g_free(data);
      g_free(path);
      g_free(dir);
      g_key_file_unref(k);
      start_job(make_job("UID SEARCH ALL"));
    } else
      gtk_label_set_text(
          GTK_LABEL(status),
          "Vérifiez les serveurs, l’adresse et les identifiants.");
  }
  gtk_entry_set_text(GTK_ENTRY(entries[4]), "");
  gtk_widget_destroy(d);
}
static void refresh(GtkButton *b, gpointer unused) {
  if (!password) {
    configure(b, unused);
    return;
  }
  start_job(make_job("UID SEARCH ALL"));
}
static void compose(GtkButton *b, gpointer unused) {
  (void)b;
  (void)unused;
  if (!password) {
    configure(NULL, NULL);
    return;
  }
  if (busy)
    return;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Nouveau message", GTK_WINDOW(window), GTK_DIALOG_MODAL, "Annuler",
      GTK_RESPONSE_CANCEL, "Envoyer", GTK_RESPONSE_ACCEPT, NULL);
  gtk_window_set_default_size(GTK_WINDOW(d), 650, 450);
  GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(d)),
            *to = gtk_entry_new(), *subject = gtk_entry_new(),
            *text = gtk_text_view_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(to), "Destinataire");
  gtk_entry_set_placeholder_text(GTK_ENTRY(subject), "Objet");
  gtk_box_pack_start(GTK_BOX(box), to, FALSE, FALSE, 8);
  gtk_box_pack_start(GTK_BOX(box), subject, FALSE, FALSE, 8);
  gtk_box_pack_start(GTK_BOX(box), text, TRUE, TRUE, 8);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const char *recipient = gtk_entry_get_text(GTK_ENTRY(to)),
               *title = gtk_entry_get_text(GTK_ENTRY(subject));
    if (strchr(recipient, '@') && !strchr(recipient, '\r') &&
        !strchr(recipient, '\n') && !strchr(title, '\r') &&
        !strchr(title, '\n')) {
      GtkTextIter a, z;
      GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text));
      gtk_text_buffer_get_bounds(buffer, &a, &z);
      char *contents = gtk_text_buffer_get_text(buffer, &a, &z, FALSE);
      GMimeMessage *m = g_mime_message_new(TRUE);
      g_mime_message_add_mailbox(m, GMIME_ADDRESS_TYPE_FROM, NULL, email);
      g_mime_message_add_mailbox(m, GMIME_ADDRESS_TYPE_TO, NULL, recipient);
      g_mime_message_set_subject(m, title, "UTF-8");
      GDateTime *now = g_date_time_new_now_local();
      g_mime_message_set_date(m, now);
      g_date_time_unref(now);
      char *id = g_mime_utils_generate_message_id(NULL);
      g_mime_message_set_message_id(m, id);
      g_free(id);
      GMimeTextPart *part = g_mime_text_part_new_with_subtype("plain");
      g_mime_text_part_set_text(part, contents);
      g_mime_part_set_content_encoding(GMIME_PART(part),
                                       GMIME_CONTENT_ENCODING_QUOTEDPRINTABLE);
      g_mime_message_set_mime_part(m, GMIME_OBJECT(part));
      GMimeFormatOptions *options = g_mime_format_options_new();
      g_mime_format_options_set_newline_format(options,
                                               GMIME_NEWLINE_FORMAT_DOS);
      char *message = g_mime_object_to_string(GMIME_OBJECT(m), options);
      g_mime_format_options_free(options);
      Job *j = make_job(NULL);
      g_string_assign(j->data, message);
      g_free(j->server);
      j->server = g_strdup(smtp);
      j->send = TRUE;
      j->recipient = g_strdup(recipient);
      j->sender = g_strdup(email);
      start_job(j);
      g_free(message);
      g_free(contents);
      g_object_unref(part);
      g_object_unref(m);
    } else
      gtk_label_set_text(GTK_LABEL(status),
                         "Adresse de destination ou objet invalide.");
  }
  gtk_widget_destroy(d);
}
int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  curl_global_init(CURL_GLOBAL_DEFAULT);
  g_mime_init();
  GKeyFile *k = g_key_file_new();
  char *config =
      g_build_filename(g_get_user_config_dir(), "ruxen", "mail.ini", NULL);
  if (g_key_file_load_from_file(k, config, G_KEY_FILE_NONE, NULL)) {
    imap = g_key_file_get_string(k, "Mail", "imap", NULL);
    smtp = g_key_file_get_string(k, "Mail", "smtp", NULL);
    email = g_key_file_get_string(k, "Mail", "email", NULL);
    username = g_key_file_get_string(k, "Mail", "username", NULL);
  }
  g_free(config);
  g_key_file_unref(k);
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(window), "Ruxen Courrier");
  gtk_window_set_default_size(GTK_WINDOW(window), 1000, 650);
  GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12),
            *bar = gtk_header_bar_new();
  gtk_header_bar_set_title(GTK_HEADER_BAR(bar), "Courrier");
  gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar), TRUE);
  gtk_window_set_titlebar(GTK_WINDOW(window), bar);
  const char *names[] = {"Compte", "Actualiser", "Écrire"};
  GCallback actions[] = {G_CALLBACK(configure), G_CALLBACK(refresh),
                         G_CALLBACK(compose)};
  for (int i = 0; i < 3; i++) {
    GtkWidget *button = gtk_button_new_with_label(names[i]);
    g_signal_connect(button, "clicked", actions[i], NULL);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(bar), button);
  }
  gtk_container_add(GTK_CONTAINER(window), outer);
  GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL),
            *left = gtk_scrolled_window_new(NULL, NULL),
            *right = gtk_scrolled_window_new(NULL, NULL);
  list = gtk_list_box_new();
  gtk_container_add(GTK_CONTAINER(left), list);
  body = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(body), FALSE);
  gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(body), GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_left_margin(GTK_TEXT_VIEW(body), 24);
  gtk_text_view_set_right_margin(GTK_TEXT_VIEW(body), 24);
  gtk_container_add(GTK_CONTAINER(right), body);
  gtk_paned_pack1(GTK_PANED(paned), left, FALSE, FALSE);
  gtk_paned_pack2(GTK_PANED(paned), right, TRUE, FALSE);
  gtk_paned_set_position(GTK_PANED(paned), 270);
  gtk_box_pack_start(GTK_BOX(outer), paned, TRUE, TRUE, 0);
  status = gtk_label_new("Configurez votre compte IMAP / SMTP sécurisé pour "
                         "recevoir et envoyer vos messages.");
  gtk_label_set_line_wrap(GTK_LABEL(status), TRUE);
  gtk_box_pack_end(GTK_BOX(outer), status, FALSE, FALSE, 8);
  show_text(
      "Bienvenue dans Courrier\n\nVotre messagerie dans Ruxen.\nConnectez un "
      "compte avec le bouton Compte.\n\nPremière version : boîte de réception, "
      "lecture en texte et envoi.\nLes fournisseurs qui exigent exclusivement "
      "OAuth ne sont pas encore pris en charge.");
  g_signal_connect(list, "row-selected", G_CALLBACK(message_selected), NULL);
  g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  gtk_widget_show_all(window);
  gtk_main();
  if (password) {
    explicit_bzero(password, strlen(password));
    g_free(password);
  }
  return 0;
}
