# 项目内置依赖库

## SparkFun_APDS9960（手势传感器）

**必须用本目录下的版本，不要用 Arduino 库管理器安装的原版。**

原因：乐伴实装的 GY-9960 模块芯片 ID 是 `0x9E`（国产克隆片），不在原版 SparkFun 库白名单（`0xAB`/`0x9C`）里。原版 `init()` 会直接返回失败，手势功能静默停用。

本项目版本已打补丁：

- `src/SparkFun_APDS9960.h` L36：新增 `#define APDS9960_ID_3 0x9E`
- `src/SparkFun_APDS9960.cpp` L66：`init()` 白名单加入 `APDS9960_ID_3`

### 安装方法

把 `src/` 下两个文件复制到 Arduino 库目录，覆盖同名文件：

```
<文档>/Arduino/libraries/SparkFun_APDS9960_RGB_and_Gesture_Sensor/src/
```

Windows 默认路径：`C:\Users\lzq19\Documents\Arduino\libraries\SparkFun_APDS9960_RGB_and_Gesture_Sensor\src\`

本机原始文件的备份在同目录 `SparkFun_APDS9960.h.bak` / `.cpp.bak`。

### 换电脑/重装库后

手势无法使用时，打开串口看这一行：

```
[手势] chipID=0x9E
[手势] 未检测到, 功能停用
```

若 chipID 有值但"功能停用"，就是这个库补丁没装。其他功能（提醒/语音/电机/网页）不受影响。
