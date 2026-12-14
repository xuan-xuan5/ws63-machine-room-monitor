# WS63 小机房温湿度监测系统

基于海思 WS63 芯片（HiHope NearLink DK WS63E V03 开发板）的小机房环境监测项目。开发板通过 AHT20 传感器采集温度、湿度，在 SSD1306 OLED 屏上本地显示，并每隔 5 秒通过 MQTT 协议上报到华为云 IoTDA 平台；云端下发命令时，板载蜂鸣器按指令报警。

本仓库为该项目在 WS63 SDK（`fbb_ws63`）中编写的应用代码，未包含 SDK 源码与交叉编译工具链。

## 功能点

1. **温湿度采集**：AHT20 传感器通过 I2C 读取温度、湿度，读取失败时自动跳过本次数据，避免上报无效值（0 值过滤）。
2. **本地显示**：SSD1306 OLED（128×64）实时刷新 `Temp:xx.xx C` 与 `Humi:xx.xx %` 两行数据。
3. **数据上云**：温度湿度组成 JSON 报文，按 MQTT QoS 1 发布到华为云属性上报主题，上报周期 5 秒。
4. **云端控制**：订阅云端命令主题，解析下发的 JSON 命令，通过 PWM 驱动蜂鸣器鸣叫/静音。
5. **断线自恢复**：WiFi 连接失败自动重试；MQTT 发布失败或连接断开时销毁客户端、重连 WiFi 后重新建链。

## 数据流

```
AHT20 传感器 ──I2C──> mqtt_demo.c（采集任务）
                          ├──> SSD1306 OLED 本地显示
                          └──> 消息队列 ──> MQTT 上报任务 ──> 华为云 IoTDA（属性上报）
华为云 IoTDA ──命令下发──> MQTT 回调 ──> 消息队列 ──> cJSON 解析 ──> PWM 蜂鸣器
```

采集任务与 MQTT 任务通过 OSAL 消息队列解耦，队列消息类型 `EN_MSG_REPORT` 表示待上报数据、`EN_MSG_PARS` 表示待解析的云端命令。

## 目录结构

```
mqtt/
├── mqtt_demo.c              # 主程序：任务创建、联网、MQTT 建链、上报与命令处理
├── mqtt_demo.h              # 消息结构体与消息类型定义
├── CMakeLists.txt           # 源文件与头文件路径配置
├── wifi/wifi_connect.c      # WiFi STA 连接
├── environment/aht20.c      # AHT20 驱动（I2C 初始化与读取）
├── environment/aht20_test.c # 温湿度读取任务封装
├── environment/ssd1306.c    # OLED 驱动
├── environment/ssd1306_fonts.c
├── cjson/cjson_demo.c       # JSON 报文组装与命令解析
└── beep/pwm_demo.c          # PWM 蜂鸣器控制
led/
└── led_example.c            # GPIO 点灯示例（硬件自检用）
```

## 主要参数

| 项目 | 取值 |
| --- | --- |
| 上报周期 | 5 秒（`REPORT_PERIOD`） |
| MQTT QoS | 1 |
| KeepAlive | 60 秒 |
| 属性上报主题 | `$oc/devices/{device_id}_{node_id}/sys/properties/report` |
| 命令下发主题 | `$oc/devices/{device_id}_{node_id}/sys/commands/#` |
| 上报报文 | `{"service_id":"Environment","properties":{"temperature":"25.30","humidity":"60.10"}}` |

## 编译与烧录

1. 将 `mqtt`、`led` 两个目录放回 SDK 的 `src/application/samples/peripheral/` 下。
2. 在 SDK 配置中开启示例开关 `SAMPLE_SUPPORT_MQTT`（`src/application/samples/peripheral/Kconfig`，需先使能 `ENABLE_PERIPHERAL_SAMPLE`），或使用 HiSpark Studio 的图形化配置勾选 “Support MQTT Sample”。
3. 在 SDK 根目录 `src/` 下执行 `python build.py`，或直接用 HiSpark Studio 编译；生成的固件位于 `src/output/ws63/acore/ws63-liteos-app/`。
4. 用 BurnTool 通过串口烧录到开发板。

## 运行前需要填写自己的参数

出于信息安全考虑，仓库中的设备凭证与 WiFi 密码已替换为占位符，运行前请修改 `mqtt/mqtt_demo.c` 顶部：

```c
#define ADDRESS  "tcp://<your-endpoint>.st1.iotda-device.cn-north-4.myhuaweicloud.com"
#define CLIENTID "<device_id>_<node_id>_0_0_<timestamp>"
char *g_username = "<device_id>_<node_id>";
char *g_password = "<device_secret>";
#define CONFIG_WIFI_SSID "YOUR_WIFI_SSID"
#define CONFIG_WIFI_PWD  "YOUR_WIFI_PASSWORD"
```

各项对应华为云 IoTDA 控制台“设备详情”中的设备接入域名、设备 ID、设备密钥，以及现场路由器的 WiFi 名称和密码。

## 硬件清单

- HiHope_NearLink_DK_WS63E_V03 开发板
- AHT20 温湿度传感器模块（I2C）
- SSD1306 OLED 显示屏（I2C，128×64）
- 有源蜂鸣器（PWM 驱动）