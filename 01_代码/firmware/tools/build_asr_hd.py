# -*- coding: utf-8 -*-
"""生成乐伴吃药提醒专用 ASRPRO 天问 Block 工程 (.hd)

以天问官方示例「10.引脚低电平控制播报.hd」为模板，保证播报 ID 由天问自动分配并合成音频。
需求来源：README.md / 硬件与功能说明 / 底板v1引脚分配
- PA0 吃药 / PA1 活动 / PA2 晚安 / PA3 确认回应：单线低电平 150ms 脉冲触发
- PA6：识别到"知道了"后拉低 250ms 输出给 ESP32 GPIO10（确认）
- 输入上拉，空闲高

关键：播报必须用 asr_event_play_audio 图形积木（天问自动分配 ID 并合成 TTS 音频），
不能用固定 playid 的 asr_add_id —— 后者编译后音频不会被合成，play_audio 调的是空 ID。
"""
OUT = r"C:\Users\lzq19\Desktop\乐伴语音模块_吃药提醒.hd"

WORDS = ["该吃药啦，记得喝水", "坐久啦，起来活动活动", "不早啦，早点休息，晚安", "好的"]

# 识别成功后保持唤醒的时长（秒）。到点系统会播"我先休息啦"进休眠。
# 原来 15 秒太短，响应一次后很快就休眠；改 120 秒留足连续对话窗口。
WAKE_HOLD_SEC = 120

# 互动对话词：(识别词, 回复语, ID)
# ID 用 10~19，避开唤醒词0与确认词6；都在 0~499 用户自定义区。
# 回复语由天问模块自己合成播报，ESP32 无需参与（离线剧本对话）。
CHAT = [
    ("你好",     "你好呀，很高兴见到你",        10),
    ("早上好",   "早上好，今天也要开开心心",    11),
    ("陪我聊天", "我在这儿陪着你呢",            12),
    ("我难受",   "不舒服要告诉家人哦",          13),
    ("睡不着",   "别着急，我陪你说说话",        14),
    ("我孤单",   "我一直在这儿陪着你",          15),
    ("你真棒",   "谢谢夸奖，我很开心",          16),
    ("你叫什么", "我是小乐，你的小伙伴",        17),
    ("谢谢你",   "不客气，能陪你我很开心",      18),
    ("晚安",     "晚安，早点休息，好梦",        19),
]

# A方案报时：识别词 ID 20"现在几点"，串口 RX=PB_6 收主控发的 HHMM\n
TIME_ID = 20
TIME_WORD = "现在几点"
TIME_BAUD = 9600

_uid = [0]


def uid(p="b"):
    _uid[0] += 1
    return "%s%d" % (p, _uid[0])


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


def shnum(n, i=None):
    return '<shadow type="math_number" id="%s"><field name="NUM">%d</field></shadow>' % (i or uid("n"), n)


def pinsh(p, i=None):
    return '<shadow type="pins_digital" id="%s"><field name="PIN">%d</field></shadow>' % (i or uid("ps"), p)


def blk(t, fields=None, values=None, statement=None, nxt=None, xy=None, bid=None, comment=None, mutation=None):
    bid = bid or uid()
    a = 'type="%s" id="%s"' % (t, bid)
    if xy:
        a += ' x="%d" y="%d"' % xy
    s = ""
    if fields:
        for k, v in fields:
            s += '<field name="%s">%s</field>' % (k, v)
    if comment:
        s += '<comment pinned="false" h="80" w="160">%s</comment>' % comment
    if mutation:
        s += mutation
    if values:
        for k, v in values:
            s += '<value name="%s">%s</value>' % (k, v)
    if statement:
        for k, v in statement:
            s += '<statement name="%s">%s</statement>' % (k, v)
    if nxt:
        s += "<next>%s</next>" % nxt
    return "<block %s>%s</block>" % (a, s)


# ============ setup（照抄官方示例结构） ============
chain = blk("asr_speak", bid="speak1",
            fields=[("VOICE_SET", "小蝶-清新女声"), ("vol", "10"), ("speed", "10")])
chain = blk("asr_welcom", bid="wel1", fields=[("NAME", "我是小乐，说小乐小乐叫醒我")], nxt=chain)
chain = blk("asr_sleep", bid="sle1", fields=[("NAME", "我先休息啦，说小乐小乐叫醒我")], nxt=chain)
chain = blk("asr_id", bid="wid0",
            fields=[("ASR", "小乐小乐"), ("leibie", "唤醒词"), ("huifu", "我在呢"), ("id", "0")], nxt=chain)
chain = blk("asr_id", bid="wid6",
            fields=[("ASR", "知道了"), ("leibie", "命令词"), ("huifu", ""), ("id", "6")], nxt=chain)
# 报时识别词
chain = blk("asr_id", bid="widt",
            fields=[("ASR", TIME_WORD), ("leibie", "命令词"), ("huifu", ""), ("id", str(TIME_ID))], nxt=chain)
# 互动对话词（模块自主识别回复，ESP32 不参与）
for word, reply, wid in reversed(CHAT):
    chain = blk("asr_id", bid="chat%d" % wid,
                fields=[("ASR", word), ("leibie", "命令词"), ("huifu", reply), ("id", str(wid))], nxt=chain)
# 0-3 输入 + 上拉；PA6 输出
for p in (3, 2, 1, 0):
    chain = blk("gpio_funmode_setup", bid="pin%ddir" % p,
                fields=[("PIN", str(p)), ("fun", "FIRST_FUNCTION/input")], nxt=chain)
    chain = blk("asrpro_io_pull", bid="pull%d" % p,
                fields=[("NAME", "DPMU_IO_PULL_UP")],
                values=[("NAME", pinsh(p, "pullps%d" % p))], nxt=chain)
chain = blk("gpio_funmode_setup", bid="pin6dir",
            fields=[("PIN", "6"), ("fun", "FIRST_FUNCTION/output")], nxt=chain)
# 串口积木：确保 HardwareSerial.h 被 include; RX=PB_6 接主控 GPIO20
# 用 baud 阴影块传 9600
serial_baud = '<shadow type="baud" id="sbaud1"><field name="baud">9600</field></shadow>'
chain = blk("serial_begin", bid="serinit",
            fields=[("serial_select", "Serial"), ("TX", "PB_5"), ("RX", "PB_6")],
            values=[("CONTENT", serial_baud)], nxt=chain)
setup = blk("setup", bid="setup1", xy=(0, 0),
            statement=[("DO", blk("block_with_textarea", bid="txt0",
                                  fields=[("input", "//需要操作系统启动前初始化的内容")], nxt=chain))])

# ============ hardware_init：PA6 空闲高 + 串口初始化 ============
# 串口 RX=PB_6 接主控 GPIO20(TX); 9600 波特率, 每秒收一帧 "HHMM\n"
hw_c = blk("gpio_digitalw", bid="pa6idle",
           values=[("PIN", shnum(6, "pa6pin")), ("hg", shnum(1, "pa6hi"))])
hw_init_text = ("//启动后初始化\n"
                "//确认线 PA6 空闲高\n"
                "//报时串口: RX=PB_6, 9600, 收主控发来的 HHMM\\n\n"
                "Serial.begin(9600);")
hw = blk("hardware_init", bid="hw1", xy=(20, 410),
         statement=[("DO", blk("block_with_textarea", bid="txt1",
                                fields=[("input", hw_init_text)], nxt=hw_c))])

# ============ pins_attached 线程：四路触发播报（全图形积木，照抄官方示例） ============
# 官方结构：if(gpio_digitalr==0) -> enter_wakeup(5) -> asr_event_play_audio
# 注意：天问示例本身就是电平触发，靠 play_audio 播放期间阻塞 + delay 防重复。
loop = blk("haodabit_DELAY1", bid="d20", values=[("ioinput", shnum(20, "d20n"))])
for idx in (3, 2, 1, 0):
    play = blk("asr_event_play_audio", bid="ap%d" % idx, fields=[("audio", WORDS[idx])])
    enter = blk("enter_wakeup", bid="ew%d" % idx,
                values=[("num", shnum(5, "ewn%d" % idx))], nxt=play)
    cmp = blk("logic_compare", bid="cmp%d" % idx, fields=[("OP", "EQ")],
              values=[("A", blk("gpio_digitalr", bid="gr%d" % idx, values=[("PIN", pinsh(idx, "gps%d" % idx))])),
                      ("B", shnum(0, "z0_%d" % idx))])
    iff = blk("controls_if", bid="if%d" % idx, values=[("IF0", cmp)], statement=[("DO0", enter)], nxt=loop)
    loop = iff
pins = blk("thread_app", bid="thr1", xy=(0, 1100),
           fields=[("app_name", "pins_attached"), ("uxPriority", "4"), ("mem", "256")],
           statement=[("DO", blk("controls_repeat_forever", bid="rep1", statement=[("DO", loop)]))])

# ============ 全局声明（顶层独立积木 -> 进全局 definitions_） ============
# 用 variables_declare 让 Blockly 登记变量, 保证 variables_get 生成同名 g_hour/g_min
# 顶层独立积木 getScope()=false -> 生成器写入 definitions_ (全局区)
decl_h = blk("variables_declare", bid="gdeclh", xy=(0, 1450),
             fields=[("VAR", "g_hour"), ("ioinput", "uint8_t")],
             values=[("VALUE", shnum(8, "gdhv"))])
decl_m = blk("variables_declare", bid="gdeclm", xy=(0, 1470),
             fields=[("VAR", "g_min"), ("ioinput", "uint8_t")],
             values=[("VALUE", shnum(0, "gdmv"))])
# 接收缓冲区用 textarea 全局声明
globals_decl = decl_h + decl_m + blk("block_with_textarea", bid="gdeclb", xy=(0, 1500),
                   fields=[("input", "uint8_t g_rxbuf[5]; uint8_t g_rxidx = 0;  // 串口帧缓冲")])

# ============ 串口接收线程：解析 HHMM\n -> g_hour/g_min ============
uart_c = r"""
// 接收主控串口帧: "HHMM\n"=时间(每秒) / "OK\n"=播"好的"
// 帧缓冲支持字母和数字, 换行结束
while (1) {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n') {
      if (g_rxidx >= 4) {
        uint8_t h = (g_rxbuf[0]-'0')*10 + (g_rxbuf[1]-'0');
        uint8_t m = (g_rxbuf[2]-'0')*10 + (g_rxbuf[3]-'0');
        if (h < 24 && m < 60) { g_hour = h; g_min = m; }
      } else if (g_rxidx == 2 && g_rxbuf[0]=='O' && g_rxbuf[1]=='K') {
        enter_wakeup(5);
        play_audio(10503);   // "好的"; 若调整播报词条顺序需同步改此ID
      }
      g_rxidx = 0;
    } else if ((c >= '0' && c <= '9') || c=='O' || c=='K') {
      if (g_rxidx < 4) g_rxbuf[g_rxidx++] = (uint8_t)c;
    }
  }
  delay(10);
}
""".strip("\n")
uart_thread = blk("thread_app", bid="thruart", xy=(0, 1700),
                  fields=[("app_name", "uart_rx"), ("uxPriority", "3"), ("mem", "128")],
                  statement=[("DO", blk("block_with_textarea", bid="uartcode",
                                        fields=[("input", esc(uart_c))]))])

# ============ ASR_CODE：知道了 -> PA6 低 250ms ============
act = blk("gpio_digitalw", bid="pa6h2", values=[("PIN", shnum(6, "pa6h2p")), ("hg", shnum(1, "pa6h2v"))])
act = blk("haodabit_DELAY1", bid="d250", values=[("ioinput", shnum(250, "d250n"))], nxt=act)
act = blk("gpio_digitalw", bid="pa6l1", values=[("PIN", shnum(6, "pa6l1p")), ("hg", shnum(0, "pa6l1v"))], nxt=act)
cmp6 = blk("logic_compare", bid="cmp6", fields=[("OP", "EQ")],
           values=[("A", '<block type="asr_snid" id="snid6"></block>'), ("B", shnum(6, "snid6n"))])
if6 = blk("controls_if", bid="if6", values=[("IF0", cmp6)], statement=[("DO0", act)])

# 报时播报（ID20）：全图形积木串，天问自动注册词条+分配ID
# 顺序：唤醒 -> "现在" -> 小时数字 -> "点" -> 分钟数字 -> "分"
def var_get(name, bid):
    return '<block type="variables_get" id="%s"><field name="VAR">%s</field></block>' % (bid, name)


speak_fen = blk("asr_event_play_audio", bid="sp_fen", fields=[("audio", "分")])
speak_min = blk("asr_event_play_num", bid="sp_min",
                fields=[("mode", "0")],
                values=[("num", var_get("g_min", "vg_min"))], nxt=speak_fen)
speak_dian = blk("asr_event_play_audio", bid="sp_dian", fields=[("audio", "点")], nxt=speak_min)
speak_hour = blk("asr_event_play_num", bid="sp_hour",
                 fields=[("mode", "0")],
                 values=[("num", var_get("g_hour", "vg_hour"))], nxt=speak_dian)
speak_xianzai = blk("asr_event_play_audio", bid="sp_xz", fields=[("audio", "现在")], nxt=speak_hour)
speak_enter = blk("enter_wakeup", bid="sp_ew",
                  values=[("num", shnum(5, "sp_ewn"))], nxt=speak_xianzai)

cmpt = blk("logic_compare", bid="cmpt", fields=[("OP", "EQ")],
           values=[("A", '<block type="asr_snid" id="snidt"></block>'), ("B", shnum(TIME_ID, "sntn"))])
ift = blk("controls_if", bid="ift", values=[("IF0", cmpt)],
          statement=[("DO0", speak_enter)], nxt=if6)
head = blk("set_state_enter_wakeup", bid="sta1", values=[("num", shnum(WAKE_HOLD_SEC, "sta2"))], nxt=ift)
asr_proc = blk("procedures_defnoreturn", bid="proc1", xy=(0, 620),
               fields=[("NAME", "ASR_CODE")], comment="描述该功能...",
               statement=[("STACK", blk("block_with_textarea", bid="txt2",
                                         fields=[("input", "//语音识别功能框，与语音识别成功时被自动调用一次。")], nxt=head))])

xml = ('<xml xmlns="http://www.w3.org/1999/xhtml">'
       + globals_decl + setup + hw + pins + uart_thread + asr_proc + '</xml>\n'
       + '<!-- edittype="asr_pro" -->\n'
       + '<!-- officialLib="[{"id":433,"version":"0.0.1"}]" -->\n'
       + '<!-- personalLib="[]" -->\n')

with open(OUT, "w", encoding="utf-8") as f:
    f.write(xml)
print("written:", OUT, len(xml.encode("utf-8")), "bytes")
