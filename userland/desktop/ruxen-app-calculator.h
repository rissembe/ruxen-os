#define RX_CALC_STRTOD g_ascii_strtod
#include "ruxen-calc-engine.h"
#undef RX_CALC_STRTOD
typedef struct {
  GtkWidget *entry,*result,*history,*right,*mem_text,*keys,*science,*views;
  double last,memory;gboolean have,last_eval,stored;
} RxUtilityCalc;
static char *rx_calc_display_num(double x){
  char out[96];g_ascii_formatd(out,sizeof out,"%.12g",x);
  if(strchr(out,'e'))return g_strdup(out);
  const char *point=strchr(out,'.'),*p=out+(out[0]=='-');const char *end=point?point:out+strlen(out);
  GString *s=g_string_new(out[0]=='-'?"−":"");
  while(p<end){g_string_append_c(s,*p++);if(p<end&&(end-p)%3==0)g_string_append(s," ");}
  if(point){g_string_append_c(s,',');g_string_append(s,point+1);}
  return g_string_free(s,FALSE);
}
static void rx_u_calc_memory(RxUtilityCalc *c) {
  char *n=c->stored?rx_calc_display_num(c->memory):g_strdup("Aucune valeur en mémoire");
  gtk_label_set_text(GTK_LABEL(c->mem_text),n);g_free(n);
}
static void rx_u_calc_evaluate(RxUtilityCalc *c){
  const char *s=gtk_entry_get_text(GTK_ENTRY(c->entry));
  char *original=g_strdup(s);
  GString *x=g_string_new("");
  for(const char *p=s;*p;p=g_utf8_next_char(p)){
    gunichar v=g_utf8_get_char(p);
    if(v==' '||v==0x202f||v==0xa0)continue;
    if(v==','||v==0x00d7||v==0x00f7||v==0x2212)g_string_append_c(x,v==','?'.':v==0x00d7?'*':v==0x00f7?'/':'-');
    else g_string_append_unichar(x,v);
  }
  const char *error=NULL;double result;
  if(!rx_calc_eval(x->str,&result,&error)||!isfinite(result)){
    gtk_label_set_text(GTK_LABEL(c->result),error?error:"Calcul impossible");c->have=FALSE;
  } else {
    c->last=result;c->have=TRUE;c->last_eval=TRUE;
    char *n=rx_calc_display_num(result);gtk_label_set_text(GTK_LABEL(c->result),n);
    GtkWidget *row=box(1,3),*expr=label(original,"rx-util-muted"),*value=label(n,"rx-calc-result-row");
    gtk_widget_set_halign(expr,GTK_ALIGN_END);gtk_widget_set_halign(value,GTK_ALIGN_END);
    gtk_widget_set_margin_top(row,10);gtk_widget_set_margin_bottom(row,9);
    gtk_box_pack_start(GTK_BOX(row),expr,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(row),value,FALSE,FALSE,0);
    gtk_list_box_insert(GTK_LIST_BOX(c->history),row,0);gtk_widget_show_all(row);
    GtkListBoxRow *overflow=gtk_list_box_get_row_at_index(GTK_LIST_BOX(c->history),30);
    if(overflow)gtk_widget_destroy(GTK_WIDGET(overflow));g_free(n);
  }
  g_string_free(x,TRUE);g_free(original);
}
static void rx_u_calc_enter(GtkEntry *e,gpointer data){(void)e;rx_u_calc_evaluate(data);}
static void rx_u_calc_key(GtkButton *button,gpointer data){
  RxUtilityCalc *c=data;
  const char *key=gtk_button_get_label(button);
  if(!strcmp(key,"=")){rx_u_calc_evaluate(c);return;}
  if(!strcmp(key,"C")||!strcmp(key,"CE")){
    gtk_entry_set_text(GTK_ENTRY(c->entry),"");gtk_label_set_text(GTK_LABEL(c->result),"0");
    c->have=FALSE;c->last_eval=FALSE;return;
  }
  if(!strcmp(key,"⌫")){
    int p=gtk_editable_get_position(GTK_EDITABLE(c->entry));
    if(p>0)gtk_editable_delete_text(GTK_EDITABLE(c->entry),p-1,p);
    c->last_eval=FALSE;return;
  }
  if(!strcmp(key,"MC")){c->memory=0;c->stored=FALSE;rx_u_calc_memory(c);return;}
  if(!strcmp(key,"MR")){
    if(c->stored){char n[96];g_ascii_formatd(n,sizeof n,"%.12g",c->memory);gtk_entry_set_text(GTK_ENTRY(c->entry),n);}
    c->last_eval=FALSE;return;
  }
  if(!strcmp(key,"M+")||!strcmp(key,"M−")||!strcmp(key,"MS")){
    if(!c->have)rx_u_calc_evaluate(c);
    if(c->have){c->memory=!strcmp(key,"MS")?c->last:c->memory+(!strcmp(key,"M−")?-c->last:c->last);c->stored=TRUE;rx_u_calc_memory(c);}
    return;
  }
  if(!strcmp(key,"+/−")||!strcmp(key,"%")){
    const char *s=gtk_entry_get_text(GTK_ENTRY(c->entry));
    if(*s){char *n=!strcmp(key,"%")?g_strdup_printf("(%s)/100",s):g_strdup_printf("-(%s)",s);gtk_entry_set_text(GTK_ENTRY(c->entry),n);g_free(n);}
    gtk_editable_set_position(GTK_EDITABLE(c->entry),-1);c->last_eval=FALSE;return;
  }
  if(c->last_eval){
    if(c->have&&strstr("+ − × ÷ ^",key)){char n[96];g_ascii_formatd(n,sizeof n,"%.12g",c->last);gtk_entry_set_text(GTK_ENTRY(c->entry),n);}
    else gtk_entry_set_text(GTK_ENTRY(c->entry),"");
    gtk_editable_set_position(GTK_EDITABLE(c->entry),-1);c->last_eval=FALSE;
  }
  const char *insert=!strcmp(key,"xʸ")?"^":key;
  int p=gtk_editable_get_position(GTK_EDITABLE(c->entry));
  gtk_editable_insert_text(GTK_EDITABLE(c->entry),insert,-1,&p);
  gtk_editable_set_position(GTK_EDITABLE(c->entry),p);gtk_widget_grab_focus(c->entry);
}
static GtkWidget *rx_u_calc_button(const char *key,RxUtilityCalc *c,gboolean main) {
  GtkWidget *b=gtk_button_new_with_label(key);
  rx_utility_class(b,"rx-util-panel");rx_utility_class(b,main?"rx-calc-main":"rx-calc-key");
  if(!strcmp(key,"="))rx_utility_class(b,"rx-util-accent");
  g_signal_connect(b,"clicked",G_CALLBACK(rx_u_calc_key),c);return b;
}
static void rx_u_calc_mode(GtkButton *b,gpointer data){
  RxUtilityCalc *c=data;const char *name=g_object_get_data(G_OBJECT(b),"rx-calc-mode");
  gboolean sci=!strcmp(name,"science");
  gtk_widget_set_visible(c->science,sci);
  gtk_stack_set_visible_child_name(GTK_STACK(c->views),sci||!strcmp(name,"standard")?"calc":name);
  GtkWidget *group=gtk_widget_get_parent(GTK_WIDGET(b));GList *siblings=gtk_container_get_children(GTK_CONTAINER(group));
  for(GList *l=siblings;l;l=l->next)gtk_style_context_remove_class(gtk_widget_get_style_context(l->data),"rx-util-selected");
  g_list_free(siblings);rx_utility_class(GTK_WIDGET(b),"rx-util-selected");
}
static void rx_u_calc_right(GtkButton *b,gpointer data) {
  RxUtilityCalc *c=data;const char *page=g_object_get_data(G_OBJECT(b),"rx-calc-right");
  gtk_stack_set_visible_child_name(GTK_STACK(c->right),page);
}
static void rx_u_calc_clear(GtkButton *b,gpointer data) {
  (void)b;RxUtilityCalc *c=data;GList *children=gtk_container_get_children(GTK_CONTAINER(c->history));
  for(GList *l=children;l;l=l->next)gtk_widget_destroy(l->data);g_list_free(children);
}
static void rx_u_calc_convert(GtkEditable *entry,gpointer data) {
  GtkWidget *result=data;const char *s=gtk_entry_get_text(GTK_ENTRY(entry));char *end=NULL;
  if(g_object_get_data(G_OBJECT(result),"rx-convert-base")){
    guint64 n=g_ascii_strtoull(s,&end,0);
    if(end==s||*end||s[0]=='-'){gtk_label_set_text(GTK_LABEL(result),"Entier positif, 0x… ou 0… attendu.");return;}
    GString *bits=g_string_new(NULL);
    for(guint64 q=n;;q>>=1){g_string_prepend_c(bits,(q&1)?'1':'0');if(q<2)break;}
    char *line=g_strdup_printf("Décimal : %" G_GUINT64_FORMAT "\nHexadécimal : 0x%" G_GINT64_MODIFIER "X\nBinaire : %s",n,n,bits->str);
    gtk_label_set_text(GTK_LABEL(result),line);g_free(line);g_string_free(bits,TRUE);
  }else{
    char *input=g_strdup(s);char *comma=strchr(input,',');if(comma)*comma='.';
    double n=g_ascii_strtod(input,&end);
    if(end==input||*end||!isfinite(n)){g_free(input);gtk_label_set_text(GTK_LABEL(result),"Entre une valeur en kilomètres.");return;}
    char *metres=rx_calc_display_num(n*1000),*miles=rx_calc_display_num(n/1.609344);
    char *line=g_strdup_printf("%s m\n%s mi",metres,miles);
    gtk_label_set_text(GTK_LABEL(result),line);g_free(line);g_free(metres);g_free(miles);g_free(input);
  }
}
static GtkWidget *rx_u_calc_converter(gboolean base){
  GtkWidget *p=box(1,12),*entry=gtk_entry_new(),*result=label("","rx-util-title");
  gtk_box_pack_start(GTK_BOX(p),label(base?"Conversion de bases":"Convertisseur de distance","rx-util-title"),FALSE,FALSE,0);
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry),base?"Entier en décimal ou hexadécimal":"Distance en kilomètres");
  if(base)g_object_set_data(G_OBJECT(result),"rx-convert-base",GINT_TO_POINTER(1));
  g_signal_connect(entry,"changed",G_CALLBACK(rx_u_calc_convert),result);
  gtk_box_pack_start(GTK_BOX(p),entry,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(p),result,FALSE,FALSE,0);return p;
}
static void rx_app_calculator(void) {
  app_window("Calculatrice",1115,681);rx_utility_style(window);
  RxUtilityCalc *c=g_new0(RxUtilityCalc,1);g_object_set_data_full(G_OBJECT(window),"rx-util-calc",c,g_free);
  GtkWidget *body=gtk_grid_new(),*rail=box(1,8),*center=box(1,10),*aside=box(1,12);
  gtk_container_add(GTK_CONTAINER(window),body);
  rx_utility_class(rail,"rx-util-rail");rx_utility_class(center,"rx-util-content");rx_utility_class(aside,"rx-util-side");
  gtk_widget_set_size_request(rail,225,-1);gtk_widget_set_size_request(aside,272,-1);
  gtk_widget_set_hexpand(center,TRUE);gtk_widget_set_vexpand(center,TRUE);
  gtk_widget_set_hexpand(rail,FALSE);gtk_widget_set_hexpand(aside,FALSE);
  gtk_grid_attach(GTK_GRID(body),rail,0,0,1,1);gtk_grid_attach(GTK_GRID(body),center,1,0,1,1);gtk_grid_attach(GTK_GRID(body),aside,2,0,1,1);
  const char *modes[]={"standard","science","base","convert"},*titles[]={"Standard","Scientifique","Programmeur","Convertisseur"};
  const char *icons[]={"accessories-calculator-symbolic","applications-science-symbolic","applications-development-symbolic","view-refresh-symbolic"};
  for(int i=0;i<4;i++){
    GtkWidget *b=nav_button(titles[i],icons[i]);rx_utility_class(b,"rx-util-nav");if(!i)rx_utility_class(b,"rx-util-selected");
    if(i==2){
      GtkWidget *row=gtk_bin_get_child(GTK_BIN(b));GList *children=gtk_container_get_children(GTK_CONTAINER(row));
      if(children)gtk_widget_destroy(children->data);g_list_free(children);
      GtkWidget *code=gtk_label_new("</>");gtk_widget_set_size_request(code,22,-1);
      gtk_box_pack_start(GTK_BOX(row),code,FALSE,FALSE,0);gtk_box_reorder_child(GTK_BOX(row),code,0);
    }
    g_object_set_data(G_OBJECT(b),"rx-calc-mode",(gpointer)modes[i]);
    g_signal_connect(b,"clicked",G_CALLBACK(rx_u_calc_mode),c);gtk_box_pack_start(GTK_BOX(rail),b,FALSE,FALSE,0);
  }
  GtkWidget *prefs=nav_button("Paramètres","emblem-system-symbolic");
  g_signal_connect(prefs,"clicked",G_CALLBACK(rx_utility_appearance),NULL);gtk_box_pack_end(GTK_BOX(rail),prefs,FALSE,FALSE,0);
  c->views=gtk_stack_new();gtk_stack_set_homogeneous(GTK_STACK(c->views),FALSE);
  gtk_box_pack_start(GTK_BOX(center),c->views,TRUE,TRUE,0);
  GtkWidget *calcbody=box(1,12),*display=box(1,9);rx_utility_class(display,"rx-util-panel");
  gtk_stack_add_named(GTK_STACK(c->views),calcbody,"calc");
  gtk_stack_add_named(GTK_STACK(c->views),rx_u_calc_converter(TRUE),"base");
  gtk_stack_add_named(GTK_STACK(c->views),rx_u_calc_converter(FALSE),"convert");
  c->entry=gtk_entry_new();gtk_entry_set_alignment(GTK_ENTRY(c->entry),1.0);gtk_entry_set_has_frame(GTK_ENTRY(c->entry),FALSE);
  gtk_entry_set_max_length(GTK_ENTRY(c->entry),256);rx_utility_class(c->entry,"rx-calc-expression");
  gtk_entry_set_placeholder_text(GTK_ENTRY(c->entry),"Expression");
  g_signal_connect(c->entry,"activate",G_CALLBACK(rx_u_calc_enter),c);
  c->result=label("0","rx-calc-result");gtk_widget_set_halign(c->result,GTK_ALIGN_END);
  gtk_box_pack_start(GTK_BOX(display),c->entry,FALSE,FALSE,0);
  gtk_box_pack_end(GTK_BOX(display),c->result,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(calcbody),display,FALSE,FALSE,0);
  GtkWidget *mem=box(0,7);const char *memory[]={"MC","MR","M+","M−","MS","+"};
  for(int i=0;i<6;i++)gtk_box_pack_start(GTK_BOX(mem),rx_u_calc_button(memory[i],c,FALSE),TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(calcbody),mem,FALSE,FALSE,0);
  c->science=box(0,5);const char *sci[]={"sin(","cos(","sqrt(","(","xʸ",")"};
  for(int i=0;i<6;i++)gtk_box_pack_start(GTK_BOX(c->science),rx_u_calc_button(sci[i],c,FALSE),TRUE,TRUE,0);
  gtk_widget_show_all(c->science);gtk_widget_hide(c->science);gtk_widget_set_no_show_all(c->science,TRUE);
  gtk_box_pack_start(GTK_BOX(calcbody),c->science,FALSE,FALSE,0);
  const char *keys[][4]={{"%","CE","C","⌫"},{"7","8","9","÷"},{"4","5","6","×"},{"1","2","3","−"},{"+/−","0",",","="}};
  c->keys=gtk_grid_new();gtk_grid_set_column_homogeneous(GTK_GRID(c->keys),TRUE);
  gtk_grid_set_row_homogeneous(GTK_GRID(c->keys),TRUE);gtk_grid_set_column_spacing(GTK_GRID(c->keys),8);gtk_grid_set_row_spacing(GTK_GRID(c->keys),8);
  for(int i=0;i<5;i++)for(int j=0;j<4;j++)gtk_grid_attach(GTK_GRID(c->keys),rx_u_calc_button(keys[i][j],c,TRUE),j,i,1,1);
  gtk_box_pack_start(GTK_BOX(calcbody),c->keys,TRUE,TRUE,0);
  GtkWidget *tabs=box(0,7),*historytab=button("Historique",NULL),*memorytab=button("Mémoire",NULL);
  g_object_set_data(G_OBJECT(historytab),"rx-calc-right","history");g_object_set_data(G_OBJECT(memorytab),"rx-calc-right","memory");
  g_signal_connect(historytab,"clicked",G_CALLBACK(rx_u_calc_right),c);g_signal_connect(memorytab,"clicked",G_CALLBACK(rx_u_calc_right),c);
  gtk_box_pack_start(GTK_BOX(tabs),historytab,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(tabs),memorytab,TRUE,TRUE,0);
  gtk_box_pack_start(GTK_BOX(aside),tabs,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(aside),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
  c->right=gtk_stack_new();GtkWidget *sc=gtk_scrolled_window_new(NULL,NULL);c->history=gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(c->history),GTK_SELECTION_NONE);gtk_container_add(GTK_CONTAINER(sc),c->history);
  gtk_stack_add_named(GTK_STACK(c->right),sc,"history");
  c->mem_text=label("Aucune valeur en mémoire","rx-util-muted");
  gtk_stack_add_named(GTK_STACK(c->right),c->mem_text,"memory");
  gtk_box_pack_start(GTK_BOX(aside),c->right,TRUE,TRUE,0);
  GtkWidget *clear=button("Effacer l’historique",NULL);rx_utility_class(clear,"rx-util-panel");
  g_signal_connect(clear,"clicked",G_CALLBACK(rx_u_calc_clear),c);gtk_box_pack_end(GTK_BOX(aside),clear,FALSE,FALSE,0);
#ifdef RUXEN_TEST_FIXTURES
  if(rx_test_demo()) {
    gtk_entry_set_text(GTK_ENTRY(c->entry),"(1 280 + 320) × 0,75");
    rx_u_calc_evaluate(c);
  }
#endif
}
