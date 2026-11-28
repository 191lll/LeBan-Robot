/* ============================================================
   乐伴 LeBan · 3D 打印外壳（v8 · 模块螺丝固定版）
   ------------------------------------------------------------
   v7→v8 变更：按实测模块尺寸增加固定结构——
     · OLED 27×27.5：前壁 4×长槽沉孔（M2.5+螺母，兼容孔距
       20.7×23.2 / 23×23 两种官方孔位）
     · APDS-9960 手势板：2×长槽沉孔 + 3mm 泡棉隔垫
     · 右壁喇叭：四角限位唇，沿 Y 向滑入，热熔补强
     · 电机：内壁防抬钩 ×2/侧，装电机后扣住顶部
     · 隔板 shelf：TB6612 定位凸点+2 长槽（M2.5+螺母）、
       充电模块前挡肋、ESP/ASR 插卡槽、走线孔改 Ø9
   v8.4 变更：所有模块实测高度均【含引脚】——
     · 删除 ESP32-C3 垫高块（引脚朝下自然架空，板面与其他模块齐平）
     · 充电模块实高 13 为含引脚值，板体更矮，前挡肋高度不变
   v8.6 变更：隔板装配路径修正——
     · 隔板不能直推（电机防抬钩 z13~15、底板螺柱 Ø9 z3~11 挡道）
     · 改为【倾斜约 45° 插入】：充电模块侧朝上，从底部开口送入，
       边转平边上抬，到位顶住定位围边（倾斜时板边/模块 x 偏移错开障碍）
     · 后缘开 13×2 缺口避让开关围边（原 0.35mm 干涉）
   v8.7 变更：前滑橇安装座由机身移到底板——
     · 机身删除前支撑凸台（26×16×2）+ 2× Ø6 支撑柱，底部干净无悬垂
     · 底板增加同位置垫台（Z 向高度不变，滑橇不用改）+ 2× Ø6 螺柱（M3 自攻）
     · 电池通道 44→38，避开前螺柱；底板原 Ø7 让位孔取消
   v8.8 变更：适配"板边焊排针 + 杜邦线"实况——
     · ESP/ASR 卡槽肋高 5 → 2.2（低于排针塑座 2.5，只卡板子最下缘）
     · 隔板以上净高 32.5，充电模块+排针+杜邦头约 18，线可正常弯折
   v8.9 变更：后壁两个 Type-C 口防对不准——
     · 孔由 10.4×4.4 改为 11×8 竖长孔，覆盖板平躺(口心≈23)与引脚架空(≈25.6)
     · 外侧加 15×11×0.8 导入浅凹，盲插也能找孔
   v8.10 变更：实测三处穿模修正——手势窗/孔右移 1.5（避开前左圆角）、
     喇叭四唇外移到 z 29.25/50.75、充电模块前移 1.8（避开后右圆角）
   v8.11 变更：APDS 手势板改滑入卡槽——
     · 上下导轨（唇压板内表面）+ 左侧止位肋，板从右侧推入，不用螺丝/热熔
     · 取消原 2×Ø4.5 螺丝孔（避免漏光）
   v8.12 变更：APDS 板转 90°（15.5 宽 × 20 高）——
     · 原横向 20 宽时右缘 -12.5 与 OLED（左缘 -13.5）重叠 1mm
     · 转 90° 后左右各让出 >2mm（内圆角 / OLED 都不碰）
   v8.14 变更：取消机身 4 个 Ø9 螺柱，改隔板自带 4 根落地长柱——
     · 机身内壁再无突出物，隔板直上直下推入（配电机钩让位缺口）
     · M3×20 从底板穿入→拧进隔板长柱（Ø2.7 自攻），底板+隔板两件共用一螺
   v8.15 变更：回到"螺柱留机身 + 隔板开过孔"——
     · 恢复机身 4 个 Ø9 螺柱（底板锚点，z 3~11）
     · 隔板开 4 个 Ø10.2 过孔，推入时螺柱从孔穿过，隔板落到定位围边
     · 底板 4×M3×8 照旧拧进螺柱；ESP 右肋缩短避开过孔
   v8.16 变更：隔板改为【固定】——外壳从 z=54 拆成上下两件，上盖 2 颗螺丝
     · 隔板以 fit=0 融进机身内壁，不再需要插入/对孔，充电模块与 C3 不用再对准
     · 机身 z≥54 切掉，与锥台一起做成可拆上盖 lid：内侧 3.5 高裙边插进内腔定位
     · 上盖 2×M3 自攻：从左右侧壁 (x=±36, y=+14, z=52) 横穿，拧进盖内侧 8×8 凸台
       （放 y=+14 是为躲开右壁喇叭限位唇 z50~51.5；左壁同位置对称）
     · 裙边在喇叭唇处开让位缺口，避免压唇 1.5mm
     · 隔板走线孔挪到 (0, 23.8) Ø9：避开后壁（原 y26.5 会打穿后壁 1.8 壁厚）
   螺丝体系：M3 自攻=结构；M2.5 自攻+螺母=PCB；扎带/热熔=其余
   v8.27：**不用万向球**——第三支点是前滑橇（滑橇尖与轮底同在 z=-12）；
      Ø38 球头壳在底板上无位置（电池托占 y±18，后缘仅 28.1），且 20 高对 12 离地装不下
   实测硬件：
     0.96" OLED 模块 27×27.5（可视区 21.7×10.9）
     1218-N20 侧出轴减速电机：本体 33.5×12.1×10，轴 Ø3×15 垂直于长轴
     L298N 43×43×27 → 实测为 TB6612 模块 24×20×10
     轮子 Ø40×6
     16340 电池 ×2（Ø16×34）
     按键开关 5.5×5.5

   纵向布局：
     0 ~ 19        电池区（两节 16340 躺在底板上，开盖换电池）
     2 ~ 12        电机（两侧，侧出轴穿壁）
     20 ~ 66       电子区（L298N 27 高）
     66 ~ 84       顶部棱台
   ============================================================ */

PARTS = "body";   // "body" | "lid" | "base" | "skid" | "shelf" | "all"

/* ==================== 实测参数 ==================== */
WHEEL_D = 40;
WHEEL_T = 6;
MOT_L   = 33.5;    // 电机本体长度（长轴方向）
MOT_W   = 12.1;    // 横向宽
MOT_H   = 10;      // 高
SHAFT_L = 15;      // 侧出轴长度
TRACK   = 80;

BAT_D   = 16;
BAT_LEN = 34;

OLED_WIN_W = 24;
OLED_WIN_H = 15;

BTN_W = 6;      // 顶部轻触开关本体 6×6×5（四脚朝下，v8.5 确认）
BTN_H = 6;
BTN_TOL = 0.7;  // 顶孔单边间隙（6×6 本体插入 + 热熔固定）


/* ==================== 结构参数 ==================== */
WALL  = 1.8;
SHELF = 1.5;
SHELF_FIT = 0.3;                      // 可拆隔板单边间隙
CLEAR = 1.0;
TOL   = 0.4;
R_OUT = 6;

BODY_W = TRACK - WHEEL_T - 2*CLEAR;   // 72
BODY_D = 60;
BODY_H = 66;

TAPER_H = 12;
TAPER_C = 4;

LID_SCREW_Y = 14;    // v8.16 上盖螺丝：y=+14 躲开右壁喇叭唇（y -18~+7）
LID_SCREW_Z = 50;    // v8.20：52→50——原来 Ø3.4 孔上沿到 53.7、导入锥到 54.15，
                     //        正好啃到 z=54 的口沿（看到的就是这个"穿模"）；下移到 50 后留 2.3
LID_SCREW_X = 20;    // v8.20：后壁再加 2 颗，共 4 颗（左/右 + 后壁左右）
LID_PAD_Y = BODY_D/2 - WALL - 0.3 - 1.75;   // 后凸台中心 26.15，外面与裙边 27.9 齐

H_GAP   = WHEEL_D/2 - 8;              // 12 离地（电机坐在 3mm 底板上）
Z_SHAFT = 8;                          // 电机轴高 = 底板 3 + 电机半高 5

Z_BAT_TOP = 20;                       // 电池区顶面（底板 3 + 电池 16 + 1）
Z_ELEC    = Z_BAT_TOP + SHELF;        // 21.5
Z_OLED    = 38;                       // 屏幕/手势窗中心高（下移 2mm）
Z_SPK     = 40;                       // 侧壁喇叭中心高
Y_SPK     = -9.5;                     // v8.20：-8→-9.5，喇叭前端由 6.75 让到 5.25，
                                      //        充电模块（y6~26）右后角不再顶喇叭
Z_CHG     = 25;                       // 充电模块躺放：口心 21.5 + 3.5
Z_SW      = 25;                       // 后壁电源拨动开关中心高（与接口同排）

SW_L   = 4.6;                         // 滑槽长（2.0 方拨杆 + 2.0 行程 + 0.6 余量）
SW_W   = 2.6;                         // 滑槽高（2.0 方拨杆 + 0.6 余量）
SW_R   = 0.5;                         // 滑槽四角圆角（方杆两端要留方角，不能做椭圆）
SW_BL  = 8.6;                         // 开关本体长
SW_BW  = 4.7;                         // 开关本体宽
SW_GAP = 0.3;                         // 本体单边间隙
SW_RIM = 1.2;                         // 定位围边壁厚
SW_D   = 3.0;                         // 定位围边高度（从内壁往内）

X_GEST = -22.5;                       // v8.10：由 -24 右移 1.5——原位置手势板左缘
                                      //  -34 顶进前左圆角（内圆角 R4.2）约 2.5mm
/* v8.12 APDS 手势板滑入卡槽（板转 90°：15.5 宽 × 20 高，避开 OLED 与内圆角） */
APDS_BX0 = -31.25; APDS_BX1 = -15.75;  // 板左/右边缘（宽 15.5）
APDS_BZ0 = 28.5;   APDS_BZ1 = 48.5;    // 板下/上边缘（高 20）
APDS_YF  = -BODY_D/2 + WALL + 3;       // -25.2 板前表面（离壁 3，原泡棉位）
APDS_YB  = APDS_YF + 1.6;              // -23.6 板内表面
Y_MIC  = -7;                          // 左壁咪孔前后位置（贴近 ASR-PRO 板中心）
Z_MIC  = 40;                          // 左壁咪孔高度（与屏幕、喇叭同排）
Y_SHAFT   = 6;                        // 轴心（= 轮心）前后位置
MOT_INSET = 2;                        // 轴心到齿轮箱端面距离（出轴在端部，不在中间）
Y_MOTOR   = Y_SHAFT + MOT_INSET - MOT_L/2;   // 电机本体中心：向前伸，杆在尾部
X_MOTOR = BODY_W/2 - WALL - MOT_W/2;  // 电机中心 X

BOSS_W = 26;
BOSS_D = 14;   // v8.31：16→14——垫台、滑橇、两个固定螺柱统一收进底板轮廓（前缘不再悬空）
BOSS_Y = -(BODY_D/2 - WALL - 0.1) + BOSS_D/2;   // 垫台中心 = -21.1，前缘正好贴底板前缘内侧
BOSS_H = 2;
SUP_H  = H_GAP - BOSS_H;   // 11 滑橇高度

/* ==================== v8 模块固定参数 ==================== */
SCR_D   = 3.2;   // M2.5 过孔径 / 长槽宽
SCR_CB  = 5.6;   // 沉孔宽（M2.5 蘑菇头 Ø4.7~5）
SCR_CBD = 1.2;   // 沉孔深（壁厚 1.8，余 0.6）
OLED_HX = 10.35; // OLED 孔心半距 X（实测 27×27 版，官方孔距 20.7）
OLED_HZ = 11.6;  // OLED 孔心半距 Z（官方孔距 23.2）
OLED_SL = 8;     // OLED/APDS 长槽长度（X 向可调 ±2）
APDS_DX = 7.5;   // APDS-9960 孔心距手势窗中心（实测约 15 孔距）
APDS_Z  = 45.5;  // APDS 孔心高（与手势窗上沿留 1.7mm 壁）
SPK_LIP = 8.6;   // 喇叭限位唇深（喇叭深 8 + 隙 0.6）
TB_X    = 0;     // v8.20：板中心 X——语音板 21 宽（含两侧肋）占满左侧，驱动板只能走中前
TB_Y    = -13.5; // v8.20：挪到前中——后缘 -1.5 让开充电模块（前缘 1），前缘 -25.5 让开 OLED（-26.7）
TB_HX   = 7.5;   // TB6612 孔心半距 X
TB_HY   = 9.5;   // TB6612 孔心半距 Y
CHG_X   = 20.5;  // 充电模块中心 X（25×20，口对后壁 x=22 槽）
CHG_Y   = 13.5;  // v8.20：躺放 + 转 90°——口在 20 短边上，所以必须 20(x)×25(y) 口才朝后壁
CHG_W   = 20;    // 转后 X 向宽
CHG_D   = 25;    // 转后 Y 向深（后缘仍贴 26）
CHG_X   = 16.0;  // 模块中心 X：左让开关围边 0.2（5.8）、右让喇叭 0.2（26.2）
CHG_L   = 25;    // 充电模块长（X 向）
ESP_C   = [-16, 19];  // v8.21：-25→-16，后壁两个 Type-C 口对称到 x=±16（原来 -25/+16 中点偏左 4.5）
ASR_C   = [-24, -10];     // v8.20：后移 5.5 避手势板导轨；左移 1.5 避驱动板（原右肋压进板边 1.1）

eps = 0.01;

module rbox(w, d, h, r) {
  hull() {
    for (x = [-w/2 + r, w/2 - r])
      for (y = [-d/2 + r, d/2 - r])
        translate([x, y, 0]) cylinder(r = r, h = h, $fn = 32);
  }
}

// 椭圆（跑道形）孔，平躺在 XY 面，沿 Z 挤出 d
module slot(w, h, d) {
  hull() {
    for (x = [-(w - h)/2, (w - h)/2])
      translate([x, 0, 0]) cylinder(d = h, h = d, center = true, $fn = 24);
  }
}

// 圆角矩形孔（方拨杆用），平躺 XY 面，沿 Z 挤出 d
module slot_rect(w, h, d, r) {
  hull() {
    for (x = [-(w/2 - r), (w/2 - r)])
      for (y = [-(h/2 - r), (h/2 - r)])
        translate([x, y, 0]) cylinder(r = r, h = d, center = true, $fn = 20);
  }
}

/* ==================== 机身 ==================== */
module body_raw() {
  union() {
    difference() {
    union() {
      rbox(BODY_W, BODY_D, BODY_H - TAPER_H, R_OUT);
      hull() {
        translate([0, 0, BODY_H - TAPER_H - 0.01]) rbox(BODY_W, BODY_D, 0.02, R_OUT);
        translate([0, 0, BODY_H - 0.02])
          rbox(BODY_W - 2*TAPER_C, BODY_D - 2*TAPER_C, 0.02, R_OUT);
      }
    }

    // 内腔
    translate([0, 0, -1])
      rbox(BODY_W - 2*WALL, BODY_D - 2*WALL, BODY_H - TAPER_H + 1, R_OUT - WALL);
    hull() {
      translate([0, 0, BODY_H - TAPER_H - 0.01])
        rbox(BODY_W - 2*WALL, BODY_D - 2*WALL, 0.02, R_OUT - WALL);
      translate([0, 0, BODY_H - WALL - 0.02])
        rbox(BODY_W - 2*TAPER_C - 2*WALL, BODY_D - 2*TAPER_C - 2*WALL, 0.02, R_OUT - WALL);
    }

    // 前窗
    translate([0, -BODY_D/2 + WALL/2, Z_OLED])
      cube([OLED_WIN_W + TOL, WALL + 4, OLED_WIN_H + TOL], center = true);
    translate([X_GEST, -BODY_D/2 + WALL/2, Z_OLED])
      cube([12 + TOL, WALL + 4, 8 + TOL], center = true);
    // 左壁咪孔：麦克风远离右壁喇叭（间距约 72mm），且贴近左侧 ASR-PRO 板
    translate([-BODY_W/2 + WALL/2, Y_MIC, Z_MIC])
      rotate([0, 90, 0]) cylinder(d = 6 + TOL, h = WALL + 4, center = true, $fn = 32);

    // v8.1: OLED 4×圆孔 Ø4.5（盘头 M2.5 穿墙+螺母；Ø4.5 游隙兼容两种官方孔距）
    for (sx = [-1, 1], sz = [-1, 1])
      translate([sx*OLED_HX, -BODY_D/2 + WALL/2, Z_OLED + sz*OLED_HZ])
        rotate([90, 0, 0]) cylinder(d = 4.5, h = WALL + 4, center = true, $fn = 24);
    // v8.26：OLED 孔加 Ø7.0×1.2 圆柱沉台——盘头 M2.5（头 Ø4.7、高 1.5）落进去只露 0.3，
    //        同时保留 Ø4.5 的 ±0.75 对位余量（不改成 2.9 通孔，就是怕孔距再有偏差）
    for (sx = [-1, 1], sz = [-1, 1])
      translate([sx*OLED_HX, -BODY_D/2 + 0.35, Z_OLED + sz*OLED_HZ])
        rotate([90, 0, 0]) cylinder(d = 7.0, h = 1.7, $fn = 28);
    // v8.11: APDS 改为滑入卡槽（见下方加料段），原 2×Ø4.5 螺丝孔取消（避免漏光）

    // 后窗 ×2（都躺放、口心同在 z=25；椭圆 10.4×4.4；充电模块转 90° 后口在 x=15.5）
    for (xx = [-16, 16])
      translate([xx, BODY_D/2 - WALL/2, Z_CHG])
        rotate([90, 0, 0]) slot(10.4, 4.4, WALL + 4);
    // v8.25：外侧导入浅凹由 15×11 大方块改成贴孔的椭圆圈（12.4×6.4×0.7）——
    //        原尺寸给 11×8 竖长孔配的，孔改回 10.4×4.4 后周围空一大圈，像被削掉一块皮；
    //        同时修正 x 位置（原来还留在 -25，和新孔位 -16 错开 9mm）
    for (xx = [-16, 16])
      translate([xx, BODY_D/2 - 0.35, Z_CHG]) rotate([90, 0, 0]) slot(12.4, 6.4, 0.7);
    // 后窗：电源拨动开关滑槽（SS12D07：2.0 方拨杆，行程 2.0）
    translate([0, BODY_D/2 - WALL/2, Z_SW])
      rotate([90, 0, 0]) slot_rect(SW_L, SW_W, WALL + 4, SW_R);
    // 开关外侧指扣凹槽：拨杆只比外壁高约 0.2，掏 1.4 深才拨得动
    translate([0, BODY_D/2 - 0.5, Z_SW])
      rotate([90, 0, 0]) slot_rect(14, 8, 1.4, 2);
    // 顶部按键开关孔（6×6×5 四脚轻触：本体从顶面插入，顶面与壳齐平，
    // 黑色圆帽凸出约 1.5mm 供手指按压；四脚朝下挂线，内侧热熔固定）
    translate([0, -8, BODY_H - 2])
      cube([BTN_W + BTN_TOL, BTN_H + BTN_TOL, 8], center = true);

    // 侧窗：电机轴出口
    // v8.19：由 12 宽 × 8 高 收窄成 3.6 宽(Y) × 5.0 高(Z)——
    //        原尺寸对 Ø3 轴是 ±4.5 的 Y 余量、Z 更是 0~12 全free，等于没定位；
    //        收窄后 Y 锁到 ±0.3、Z 锁到 ±1.0，轴本身就成了电机的定位销
    for (s = [-1, 1])
      translate([s * BODY_W/2, Y_SHAFT, Z_SHAFT])
        cube([WALL + 4, 3.6, 5.0], center = true);
    // 轴窗下方的退轴缺口（4.5 宽，z 0~6）：拆底板时电机轴可直接往下退出；
    // v8.19：高度 4→6，与上面轴窗底边(5.5)重叠才能连成一条通路
    for (s = [-1, 1])
      translate([s * BODY_W/2, Y_SHAFT, 3.0])
        cube([WALL + 4, 4.5, 6.0], center = true);

    // 右侧壁喇叭出音孔（v8.20：2×3=6 孔直径 3 → 3×3=9 孔直径 3.4，
    //        孔距 8×5.5，全部落在喇叭 29.5×20 的振膜区内）
    for (dy = [-8, 0, 8])
      for (dz = [-5.5, 0, 5.5])
        translate([BODY_W/2, Y_SPK + dy, Z_SPK + dz])
          rotate([0, 90, 0]) cylinder(d = 3.4, h = WALL + 4, center = true, $fn = 16);

    }

    /* ---------- 内部结构：内腔挖完后再加，否则会被腔体切掉 ---------- */

    // v8.15：恢复 4 个 Ø9 螺柱（底板螺丝锚点）——隔板改为开 Ø10.2 过孔套过去
    for (x = [-16, 16])
      for (y = [-BODY_D/2 + 6, BODY_D/2 - 6])
        translate([x, y, 3]) difference() {
          cylinder(d = 9, h = 8, $fn = 24);
          translate([0, 0, -1.5]) cylinder(d = 2.7, h = 10, $fn = 16);
        }

    // v8.16：原"隔板定位围边"（前后左右 4 段 0.5×1.0 立边，z 21.5~22.5）已整体删除——
    //        那圈立边只是挡可拆隔板别推过头，隔板既然融进机身就不需要了；
    //        删掉后隔板四周贴着墙的 1mm 台阶也没了，模块贴边更松快

    // v8.7：前支撑凸台 + 支撑螺柱已整体移至底板（原"主壳底下一坨"），
    //       机身底部不再有下垂凸台，打印无悬垂，也不挡隔板插入

    // 电源开关定位围边（在内腔挖完后加上，否则会被腔体切掉）
    translate([0, BODY_D/2 - WALL, Z_SW])
      difference() {
        translate([0, -SW_D/2, 0])
          cube([SW_BL + 2*(SW_GAP + SW_RIM), SW_D,
                SW_BW + 2*(SW_GAP + SW_RIM)], center = true);
        translate([0, -SW_D/2 + 0.4, 0])
          cube([SW_BL + 2*SW_GAP, SW_D + 2, SW_BW + 2*SW_GAP], center = true);
      }

    // v8.2: 喇叭四角限位唇（右内壁，喇叭 29.5×20×8 横放：
    //       29.5 沿 Y、20 竖直（z 30~50）、8 贴壁；竖放会插进棱台过渡区 0.75mm）
    for (zz = [29.25, 50.75])     // v8.10：唇移到喇叭 z30~50 之外（原 30.75/49.25 咬入 1.5）
      translate([BODY_W/2 - WALL - SPK_LIP/2, Y_SPK - 10.5, zz])
        cube([SPK_LIP, 8, 1.5], center = true);        // 前唇（8 长）
    for (zz = [29.25, 50.75])
      translate([BODY_W/2 - WALL - SPK_LIP/2, Y_SPK + 7.5, zz])
        cube([SPK_LIP, 5, 1.5], center = true);        // v8.20 后唇收短到 5：充电模块右缘 26 要贴到 25.6 才够位

    // ---- v8.12 APDS 手势板滑入卡槽（板转 90°：15.5 宽 × 20 高）----
    // 下导轨：底座（板下方 z 27.9~28.6）+ 唇（压住板内表面 0.9）
    translate([(APDS_BX0+APDS_BX1)/2, (-BODY_D/2 + WALL - 0.2 + APDS_YB + 0.9)/2, APDS_BZ0 - 0.6])
      cube([APDS_BX1 - APDS_BX0 + 3.0, APDS_YB + 1.1 + BODY_D/2 - WALL, 0.7], center = true);
    translate([(APDS_BX0+APDS_BX1)/2, APDS_YB + 0.5, APDS_BZ0 + 0.55])
      cube([APDS_BX1 - APDS_BX0 + 1.2, 0.9, 1.9], center = true);
    // 上导轨
    translate([(APDS_BX0+APDS_BX1)/2, (-BODY_D/2 + WALL - 0.2 + APDS_YB + 0.9)/2, APDS_BZ1 + 0.6])
      cube([APDS_BX1 - APDS_BX0 + 3.0, APDS_YB + 1.1 + BODY_D/2 - WALL, 0.7], center = true);
    translate([(APDS_BX0+APDS_BX1)/2, APDS_YB + 0.5, APDS_BZ1 - 0.55])
      cube([APDS_BX1 - APDS_BX0 + 1.2, 0.9, 1.9], center = true);
    // 左侧止位肋（板左缘 -31.25 顶住）
    translate([APDS_BX0 - 0.4, (-BODY_D/2 + WALL - 0.2 + APDS_YB + 0.9)/2, (APDS_BZ0 + APDS_BZ1)/2])
      cube([0.6, APDS_YB + 1.1 + BODY_D/2 - WALL, APDS_BZ1 - APDS_BZ0 + 1.2], center = true);

    // v8.18：删除电机防抬钩 ×4（原左右内壁各 2 个，11.5 深 × 10 长 × 1.5 厚，z 13.25~14.75）
    //        用户要求内饰清爽；且这 4 块是 11.5×10 的水平悬臂板，立着打必然下垂，本来就不该留。
    //        电机防跳改：合底板时把电机压住 + 顶部点一滴热熔（与喇叭/麦克风同样工艺）
  }
}

/* ==================== 底板（带电池托） ==================== */
module base() {
  difference() {
    union() {
      rbox(BODY_W - 2*WALL - 0.2, BODY_D - 2*WALL - 0.2, 3, R_OUT - WALL);  // v8.13：+0.2→-0.2，留 0.1 间隙
      rbox(40, 36, 19, 3);      // 电池托（v8.13：38→36，给隔板套管柱让位）
      // v8.7：前滑橇安装座（由机身移到底板）——
      //       底面 26×16×2 垫台，与原机身凸台同高，滑橇 Z 向位置不变
      //       （垫台/螺柱均与底板重叠 0.5，避免共面非流形）
      // v8.31：垫台深度 16→14、中心 -22→-21——原来跟着滑橇做到 y=-30，
      //        比底板前缘(-28.1)多伸出 1.9mm，成一舌头悬空挂着，
      //        而且两个 M3×20 一拧就往它上面拽，根部容易裂。现在收进底板轮廓内
      translate([0, BOSS_Y, -BOSS_H])
        rbox(BOSS_W, BOSS_D, BOSS_H + 0.5, 3);
      // 底板顶面 2× Ø6 螺柱（M3 自攻，z 2.5~8；y 前移 0.5 避开电池托前面共面）
      for (x = [-7, 7])
        translate([x, BOSS_Y, 2.5]) cylinder(d = 6, h = 5.5, $fn = 20);
      // v8.19：电机内侧挡筋（竖墙：2.0 厚 × 34 长 × 10.5 高，面在 x=±21.8）
      //        电机内侧面在 22.1、电池托外侧在 20，原来有 2.1 空档；轮子受侧向力会把电机顶进来。
      //        筋嵌进电池托 0.2 避免共面，与内壁 34.2 一起把电机 X 向卡死。竖墙打印不用支撑
      for (s = [-1, 1])
        translate([s*20.8, -5.5, 7.75]) cube([2.0, 27, 10.5], center = true);
    }
    // 电池通道（底面留 3mm；v8.7 由 44 缩短到 38，让开前螺柱）
    for (x = [-9.5, 9.5])
      translate([x, 0, 11.5])
        rotate([90, 0, 0]) cylinder(d = BAT_D + 1.2, h = 36, center = true, $fn = 48);
    // 底板螺钉孔：与机身内移后的螺柱对齐（x=±16）
    for (x = [-16, 16])
      for (y = [-BODY_D/2 + 6, BODY_D/2 - 6]) {
        translate([x, y, -1]) cylinder(d = 3.4, h = 10, $fn = 16);
        // v8.26：底面锥沉孔 Ø6（底板 3 厚，沉 1.6 还剩 1.4）
        translate([x, y, -0.3]) cylinder(d1 = 6.6, d2 = 3.4, h = 1.6, $fn = 28);
      }
    // v8.7：前滑橇 M3 自攻引导孔（贯穿垫台 + 底板 + 螺柱，z -3~9）
    for (x = [-7, 7])
      translate([x, BOSS_Y, -3]) cylinder(d = 2.7, h = 12, $fn = 16);
    // v8.30：原来 (0,12) 那个 Ø10 × 9 深盲坑删掉——
    //        它想当"拆底板的抠手位"，但 Ø10 塞不进手指、9 深又够不着底，
    //        而且它切进两条电池通道底面各 4mm。真正好用的抠手位是前部那块
    //        26×16×2.5 的滑橇垫台——它在底板下凸出 2mm，手指一勾就能把底板拽下来
    // v8.19：前垫台前端（伸到 y-30、超出底板轮廓的 1.8）顶住机身前面底边 0.5mm，
    //        底板会差 0.5 坐不到底 → 这一段只留到 z=0，让开墙脚
    translate([0, -29.1, 0.3]) cube([28, 1.9, 0.8], center = true);
  }
}

/* ==================== 前滑橇（桌面用） ==================== */
module skid() {
  difference() {
    union() {
      translate([0, 0, -3]) rbox(BOSS_W, BOSS_D, 3, 3);
      hull() {
        translate([0, 0, -3.2]) cube([BOSS_W, BOSS_D - 6, 0.4], center = true);
        translate([0, 0, -SUP_H]) cube([BOSS_W - 4, 2, 0.4], center = true);
      }
    }
    for (x = [-7, 7]) {
      translate([x, 0, -SUP_H - 1]) cylinder(d = 3.4, h = SUP_H + 4, $fn = 16);
      // v8.26：锥沉孔 Ø6（滑橇板 3 厚）
      translate([x, 0, -3.3]) cylinder(d1 = 6.6, d2 = 3.4, h = 1.6, $fn = 28);
    }
  }
}

/* ==================== 可拆隔板（电子托盘 v8） ==================== */
// 从底部推入，顶面顶住机身定位围边；底板电池托上沿贴 1.5mm 泡棉压紧
// v8：TB6612 定位凸点+2 长槽（M2.5+螺母）；充电模块三面围边；
//     ESP32-C3 / ASR-PRO 插卡槽（平放，热熔补强）；走线孔 Ø9
RIB_H  = 5;    // 充电模块前挡肋高（模块前缘无排针，5 高可压住）
SLOT_H = 2.2;  // v8.8：ESP/ASR 卡槽肋高——用户板边都焊了排针（塑座 2.5），
               //       肋降到 2.2 只卡板子最下缘，排针在肋上方不受阻
module shelf(fit = SHELF_FIT) {
  difference() {
    union() {
      translate([0, 0, Z_BAT_TOP])
        rbox(BODY_W - 2*WALL - 2*fit,
             BODY_D - 2*WALL - 2*fit, SHELF, 4);

      // v8.13：4 个套管柱——底部 Ø9.4 套住机身 Ø9 螺柱（自动对中），
      //        Ø2.7 自攻孔在上面；M3 从底板穿上→穿机身螺柱→拧进这里，一颗锁三件

      // v8.20：TB6612 前后两道竖围栏（1.5 厚 × 20.8 长 × 5 高）
      //        左右两侧没地方（左 0.5 就是语音板、右 1 就是充电模块），所以围前后；
      //        内面留 0.45 游隙，板子从上方落进去，两颗螺丝一锁就定位
      translate([TB_X + 0.2, TB_Y + 13.2, Z_BAT_TOP + SHELF - 0.2 + 2.5])
        cube([20.8, 1.5, 5.0], center = true);

      // TB6612 定位凸点（Ø3×1.2，板孔压在凸点上，螺丝穿板入槽）
      // v8.8：所有肋/凸点下沉 0.2 与板面重叠，避免共面导致非实体并集
      for (sx = [-1, 1], sy = [-1, 1])
        translate([TB_X + sx*TB_HX, TB_Y + sy*TB_HY, Z_BAT_TOP + SHELF - 0.2])
          cylinder(d = 3, h = 1.4, $fn = 16);

      // 充电模块前挡肋（25×20 贴后壁；模块宽 25 几乎占满托盘 x8~33，
      // 两侧无立肋空间；前挡+后壁+热熔固定）
      translate([CHG_X, CHG_Y - CHG_D/2 - 0.9, Z_BAT_TOP + SHELF - 0.2 + (RIB_H + 0.2)/2])
        cube([CHG_W - 1.6, 1.5, RIB_H + 0.2], center = true);

      // ESP32-C3 插卡槽（12.5×18 平放，两长肋夹板边）
      // v8.4：删除垫高块——实测高度含引脚，板子靠自身引脚自然架空，
      //       板面高度即与其他模块齐平，Type-C 口对准后壁槽 z=25
      // v8.8：肋高降到 SLOT_H=2.2，避开板边排针塑座（2.5 高）
      translate([ESP_C[0], ESP_C[1], Z_BAT_TOP + SHELF - 0.2 + (SLOT_H + 0.2)/2]) {
        translate([-7.15, 0, 0]) cube([1.5, 17.6, SLOT_H + 0.2], center = true);
        translate([ 7.15, -4.5, 0]) cube([1.5, 8.6, SLOT_H + 0.2], center = true);  // v8.15 让开过孔
      }

      // ASR-PRO 插卡槽（18×23.5 平放）；v8.8 肋高同降
      translate([ASR_C[0], ASR_C[1], Z_BAT_TOP + SHELF - 0.2 + (SLOT_H + 0.2)/2]) {
        translate([-9.85, 5.4, 0]) cube([1.5, 8.75, SLOT_H + 0.2], center = true);  // v8.13 让开缺口
        translate([ 9.85, 3.2, 0]) cube([1.5, 13.0, SLOT_H + 0.2], center = true);  // v8.15 让开过孔
      }
    }

    // v8.23：TB6612 的 2 条 M2.5 长槽取消——原来 z 只切到 20.75（隔板 20~21.5），
    //        等于从下面看是 2 个 0.75 深的浅坑、螺丝还顶到实心层；
    //        现改由 4 个定位凸柱（穿板孔）+ 后侧围栏定位，装配时点一滴热熔即可

    // v8.16：原 4 个 Ø10.2 过孔 + 4 个电机钩让位缺口全部删除——
    //        隔板已融进机身，不再需要"套过螺柱"和"直上直下插入"的通道，
    //        隔板四边连续贴壁，强度和支撑面都更好

    // 走线孔：v8.21 挪到后左角 Ø9——C3 移到 -16 后，原 (-11.5,22.5) 会被 C3 板压住
    translate([-29, 20, Z_BAT_TOP - 1]) cylinder(d = 9, h = SHELF + 2, $fn = 32);

    // v8.20：原后缘 13×2 开关围边避让缺口已删——围边早就和隔板融成一体，
    //        这个缺口只在隔板后缘留下两条 0.7 宽的小缝（就是看到的那两个小开口）
  }
}

/* ==================== v8.16 下机身（含固定隔板，z 0~54） ==================== */
module body() {
  difference() {
    union() {
      body_raw();
      shelf(0);                       // fit=0：隔板与内壁同宽，直接融成一体
    }
    // 切掉上盖段（z≥54）
    translate([-60, -60, BODY_H - TAPER_H]) cube([120, 120, 60]);
    // 上盖螺丝过孔 ×4：左右侧壁 (y=+14) + 后壁 (x=±20)，z 统一 50
    for (sx = [-1, 1]) {
      translate([sx*BODY_W/2, LID_SCREW_Y, LID_SCREW_Z]) rotate([0, 90, 0])
        cylinder(d = 3.4, h = 8, center = true, $fn = 16);
      translate([sx*(BODY_W/2 + 0.3), LID_SCREW_Y, LID_SCREW_Z])
        rotate([0, -sx*90, 0])
        cylinder(d1 = 6.6, d2 = 3.4, h = 1.6, $fn = 28);   // v8.26：锥沉孔，壁面处 Ø6.0
    }
    for (sx = [-1, 1]) {
      translate([sx*LID_SCREW_X, BODY_D/2, LID_SCREW_Z]) rotate([90, 0, 0])
        cylinder(d = 3.4, h = 8, center = true, $fn = 16);
      translate([sx*LID_SCREW_X, BODY_D/2 + 0.3, LID_SCREW_Z]) rotate([90, 0, 0])
        cylinder(d1 = 6.6, d2 = 3.4, h = 1.6, $fn = 28);   // v8.26：锥沉孔
    }
  }
}

/* ==================== v8.16 上盖（锥台 + 裙边，2 颗侧面螺丝） ==================== */
module lid() {
  difference() {
    union() {
      // 锥台外壳
      difference() {
        hull() {
          translate([0, 0, BODY_H - TAPER_H - 0.01]) rbox(BODY_W, BODY_D, 0.02, R_OUT);
          translate([0, 0, BODY_H - 0.02])
            rbox(BODY_W - 2*TAPER_C, BODY_D - 2*TAPER_C, 0.02, R_OUT);
        }
        hull() {
          translate([0, 0, BODY_H - TAPER_H - 0.01])
            rbox(BODY_W - 2*WALL, BODY_D - 2*WALL, 0.02, R_OUT - WALL);
          translate([0, 0, BODY_H - WALL - 0.02])
            rbox(BODY_W - 2*TAPER_C - 2*WALL, BODY_D - 2*TAPER_C - 2*WALL, 0.02, R_OUT - WALL);
        }
      }
      // 裙边：插进机身内腔（1.8 厚，z 50.5~56.5），单边留 0.3 间隙（FDM 才塞得进）
      //        z>54 那 2.5 是插进锥台内壁的：锥台内壁往上收，裙边直着上，
      //        到 56.5 处咬进 0.68 才连成一个实体（只搭一点边 CGAL 会拼不上，成 2 个独立壳）
      difference() {
        translate([0, 0, 50.5])
          rbox(BODY_W - 2*WALL - 0.6, BODY_D - 2*WALL - 0.6, 6.0, R_OUT - WALL);
        translate([0, 0, 50.0])
          rbox(BODY_W - 2*WALL - 4.6, BODY_D - 2*WALL - 4.6, 5, R_OUT - WALL - 2);
      }
      // v8.16：螺丝凸台 ×2——裙边只有 2 厚，直接攻 M3 会崩；
      //        内侧加 8×8×6.5 凸台（x 30.3~33.9），M3 咬进 3.6 深
      for (sx = [-1, 1])
        translate([sx*(BODY_W/2 - WALL - 2.1), LID_SCREW_Y, 50.75])
          cube([3.6, 8, 6.5], center = true);
      // v8.20：后壁凸台 ×2（8 宽 × 3.5 深 × 6.5 高）
      for (sx = [-1, 1])
        translate([sx*LID_SCREW_X, LID_PAD_Y, 50.75])
          cube([8, 3.5, 6.5], center = true);
    }
    // 顶部按键孔（随上盖）
    translate([0, -8, BODY_H - 2])
      cube([BTN_W + BTN_TOL, BTN_H + BTN_TOL, 8], center = true);
    // 上盖螺丝自攻孔 ×2（Ø2.5，从外侧打穿裙边+凸台）
    for (sx = [-1, 1])
      translate([sx*(BODY_W/2 - WALL - 2.1), LID_SCREW_Y, LID_SCREW_Z])
        rotate([0, 90, 0]) cylinder(d = 2.5, h = 12, center = true, $fn = 16);
    for (sx = [-1, 1])
      translate([sx*LID_SCREW_X, LID_PAD_Y, LID_SCREW_Z])
        rotate([90, 0, 0]) cylinder(d = 2.5, h = 10, center = true, $fn = 16);
    // v8.16：右壁喇叭上唇让位缺口（唇 z 50~51.5，紧贴内壁；不切会压唇 1.0）
    translate([BODY_W/2 - 2.4, Y_SPK, 50.4])
      cube([7, 30, 3.2], center = true);
    // v8.28：裙边顶部那片实心隔膜挖成 4 宽的环——
    //        裙边外轮廓 6.0 高(50.5~56.5)、内腔只挖到 5.0 高(50~55)，
    //        所以 55~56.5 是一整片 67.8×55.8 的实心隔膜；倒扣打印时它就是
    //        64×52 的全跨悬空桥（实测 3593mm²），必塌。挖掉中间只留 4 宽法兰，桥接 4mm 没问题
    translate([0, 0, 55.0])
      rbox(BODY_W - 2*WALL - 0.6 - 8, BODY_D - 2*WALL - 0.6 - 8, 2.0, R_OUT);
    // v8.24：前裙边在 OLED 上方让位——OLED 板 27.5 高、中心 z38 → 顶面 51.75，
    //        裙边底在 50.5，实测压进去 1.25。切掉 |x|≤15 那段裙边的 50.2~52.3，
    //        留下 52.3~56.5（插进机身仍有 1.7 定位量）
    translate([0, -27.6, 51.25]) cube([31, 5.2, 2.1], center = true);
  }
}

module all_parts() {
  body();                              // v8.16：隔板已融进机身，不再单列
  translate([0, 0, 0]) lid();
  base();
  translate([0, -BODY_D/2 - BOSS_D/2 - 12, -H_GAP + 2]) skid();
}

if (PARTS == "body") body();
else if (PARTS == "base") base();
else if (PARTS == "skid") skid();
else if (PARTS == "shelf") shelf();
else if (PARTS == "lid") lid();
else all_parts();
