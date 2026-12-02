/* LIFT moved to ReMOD. The visual offsets shared by the beam / explosion /
 * particle hooks stay zero; ReMOD shifts their inputs before our hooks run. */
u32 lift_y[2];
static u32 lift_pixels(u32 side){(void)side;return 0;}
static void lift_sync(void){}
static void lift_prepare(void){}
extern unsigned long long lift_hidden_body(FS_ARGS);
unsigned long long lift_hidden_call(FS_ARGS){return lift_hidden_body(FS_PASS);}
static void lift_draw(void){}
