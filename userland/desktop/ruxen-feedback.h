/* Native short system cues. They never record audio and respect the sound switch. */
typedef enum { RX_FEEDBACK_TRASH,RX_FEEDBACK_MUTE,RX_FEEDBACK_UNMUTE,
  RX_FEEDBACK_LOWER,RX_FEEDBACK_RAISE,RX_FEEDBACK_TRASH_BREEZE } RxFeedback;
static GBytes *rx_feedback_pcm(RxFeedback cue) {
  const int hz=22050;
  const gboolean trash=cue==RX_FEEDBACK_TRASH||cue==RX_FEEDBACK_TRASH_BREEZE;
  const gboolean step=cue==RX_FEEDBACK_LOWER||cue==RX_FEEDBACK_RAISE;
  const int n=trash?4900:step?1460:2200;
  gint16 *out=g_new(gint16,n);guint32 x=0x9ea5a4d3u;
  double low=0,slow=0;
  for(int i=0;i<n;i++){
    double t=i/(double)hz,q=i/(double)n,y=0;
    double edge=sin(G_PI*q);edge*=edge;
    if(trash) {
      x^=x<<13;x^=x>>17;x^=x<<5;
      double noise=(x&65535)/32767.5-1.0;
      low+=.145*(noise-low);slow+=.033*(noise-slow);
      if(cue==RX_FEEDBACK_TRASH)
        y=.26*(low-.78*slow)*edge*exp(-1.3*q)+.045*sin(2*G_PI*(148*t-70*t*t))*edge*exp(-2*q);
      else {
        const double s=MAX(0.,q-.53);
        const double tick=sin(G_PI*MIN(1.,s*4.5))*exp(-13*s);
        y=.15*low*edge+.08*sin(2*G_PI*229*t)*tick;
      }
    }else{
      gboolean rising=cue==RX_FEEDBACK_RAISE||cue==RX_FEEDBACK_UNMUTE;
      double f0=step?(rising?480:405):(rising?330:470);
      double f1=step?(rising?666:298):(rising?535:258);
      double ph=2*G_PI*(f0*t+(f1-f0)*t*q*.5);
      y=(step?.090:.112)*(sin(ph)+.12*sin(2*ph))*edge;
    }
    out[i]=GINT16_TO_LE((gint16)lround(CLAMP(y,-1.,1.)*28000));
  }
  return g_bytes_new_take(out,n*sizeof *out);
}
static void rx_feedback_done(GObject *obj,GAsyncResult *r,gpointer unused) {
  (void)unused;g_subprocess_communicate_finish(G_SUBPROCESS(obj),r,NULL,NULL,NULL);
}
static void rx_feedback_play(RxFeedback cue){
  char *on=pref_string("system-feedback-sounds","1");gboolean enabled=strcmp(on,"0")!=0;g_free(on);
  static gint64 last;gint64 now=g_get_monotonic_time();
  if(!enabled||now-last<125000||!g_file_test("/usr/bin/aplay",G_FILE_TEST_IS_EXECUTABLE))return;
  GSubprocess *p=g_subprocess_new(G_SUBPROCESS_FLAGS_STDIN_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,NULL,
      "/usr/bin/aplay","-q","-t","raw","-f","S16_LE","-r","22050","-c","1",NULL);
  if(!p)return;
  if(cue==RX_FEEDBACK_TRASH){
    char *style=pref_string("trash-feedback-style","paper");
    if(!strcmp(style,"breeze"))cue=RX_FEEDBACK_TRASH_BREEZE;
    g_free(style);
  }
  last=now;GBytes *pcm=rx_feedback_pcm(cue);
  g_subprocess_communicate_async(p,pcm,NULL,rx_feedback_done,NULL);
  g_bytes_unref(pcm);g_object_unref(p);
}

static void rx_feedback_level(GtkRange *range,gpointer unused) {
  (void)unused;
  gint current=(gint)lround(gtk_range_get_value(range));
  int prior=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(range),"rx-feedback-level"))-1;
  if(prior<0){g_object_set_data(G_OBJECT(range),"rx-feedback-level",GINT_TO_POINTER(current+1));return;}
  if(abs(current-prior)<3)return;
  g_object_set_data(G_OBJECT(range),"rx-feedback-level",GINT_TO_POINTER(current+1));
  rx_feedback_play(current>prior?RX_FEEDBACK_RAISE:RX_FEEDBACK_LOWER);
}
