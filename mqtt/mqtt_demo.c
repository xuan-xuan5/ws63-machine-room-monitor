#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "MQTTClient.h"
#include "MQTTClientPersistence.h"
#include "osal_debug.h"
#include "los_memory.h"
#include "los_task.h"
#include "soc_osal.h"
#include "app_init.h"
#include "common_def.h"
#include "wifi_connect.h"
#include "watchdog.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "cjson_demo.h"
#include "aht20_test.h"
#include "aht20.h"
#include "pwm_demo.h"

#include "mqtt_demo.h"

/* ================= 华为云「小机房监测」设备参数（新凭证） ================= */
#define ADDRESS  "tcp://<your-endpoint>.st1.iotda-device.cn-north-4.myhuaweicloud.com"
#define CLIENTID "<device_id>_<node_id>_0_0_<timestamp>"

char *g_username = "<device_id>_<node_id>";
char *g_password = "<device_secret>";
/* ======================================================================== */

#define QOS 1

#define CONFIG_WIFI_SSID "YOUR_WIFI_SSID"
#define CONFIG_WIFI_PWD  "YOUR_WIFI_PASSWORD"
#define MQTT_STA_TASK_PRIO 24
#define MQTT_STA_TASK_STACK_SIZE 0x1000
#define MSG_QUEUE_SIZE 32
#define REPORT_PERIOD 5      /* 每 5 秒上报一次 */

static unsigned long g_msg_queue;
volatile MQTTClient_deliveryToken deliveredtoken;

MQTTClient client;
extern int MQTTClient_init(void);

void delivered(void *context, MQTTClient_deliveryToken dt)
{
    unused(context);
    printf("Message with token value %d delivery confirmed\r\n", dt);
    deliveredtoken = dt;
}

int msgArrved(void *context, char *topic_name, int topic_len, MQTTClient_message *message)
{
    unused(context);
    unused(topic_len);

    MQTT_msg *receive_msg = osal_kmalloc(sizeof(MQTT_msg), 0);
    if (receive_msg == NULL) {
        printf("receive_msg malloc failed\r\n");
        return -1;
    }

    printf("mqtt_message_arrive() success, the topic is %s, the payload is %s \n",
           topic_name, message->payload);

    receive_msg->msg_type = EN_MSG_PARS;
    receive_msg->receive_payload = message->payload;

    uint32_t ret = osal_msg_queue_write_copy(g_msg_queue, receive_msg, sizeof(MQTT_msg), OSAL_WAIT_FOREVER);
    if (ret != 0) {
        printf("ret = %#x\r\n", ret);
        osal_kfree(receive_msg);
        return -1;
    }

    return 1;
}

void connlost(void *context, char *cause)
{
    unused(context);
    printf("mqtt_connection_lost() error, cause: %s\n", cause);
}

int mqtt_subscribe(const char *topic)
{
    printf("subscribe start\r\n");

    int rc = MQTTClient_subscribe(client, topic, QOS);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("subscribe failed, rc=%d\r\n", rc);
        return rc;
    }

    printf("subscribe success\r\n");
    return 0;
}

int mqtt_publish(const char *topic, MQTT_msg *report_msg)
{
    MQTTClient_message pubmsg = MQTTClient_message_initializer;
    MQTTClient_deliveryToken token;
    int rc = 0;

    char *msg = make_json("Environment", report_msg->temp, report_msg->humi);
    if (msg == NULL) {
        printf("make_json failed\r\n");
        return -1;
    }

    pubmsg.payload = msg;
    pubmsg.payloadlen = (int)strlen(msg);
    pubmsg.qos = QOS;
    pubmsg.retained = 0;

    rc = MQTTClient_publishMessage(client, topic, &pubmsg, &token);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("mqtt_publish failed, rc=%d\r\n", rc);
    }

    printf("mqtt_publish(), the payload is %s, the topic is %s\r\n", msg, topic);

    osal_kfree(msg);
    msg = NULL;

    return rc;
}

int mqtt_connect(void)
{
    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    int rc;

    printf("start mqtt sync subscribe...\r\n");

    MQTTClient_init();

    rc = MQTTClient_create(&client, ADDRESS, CLIENTID, MQTTCLIENT_PERSISTENCE_NONE, NULL);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("MQTTClient_create failed, rc=%d\r\n", rc);
        return -1;
    }

    conn_opts.keepAliveInterval = 60;
    conn_opts.cleansession = 1;

    if (g_username != NULL) {
        conn_opts.username = g_username;
        conn_opts.password = g_password;
    }

    MQTTClient_setCallbacks(client, NULL, connlost, msgArrved, delivered);

    rc = MQTTClient_connect(client, &conn_opts);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("Failed to connect, return code %d\n", rc);
        return -1;
    }

    printf("connect success\r\n");
    return 0;
}

int mqtt_task(void)
{
    MQTT_msg *report_msg = osal_kmalloc(sizeof(MQTT_msg), 0);
    int ret = 0;
    int prc = 0;
    uint32_t resize = sizeof(MQTT_msg);
    char *beep_status = NULL;
    char *cmd_topic = NULL;
    char *report_topic = NULL;

    if (report_msg == NULL) {
        printf("mqtt task malloc failed\r\n");
        return -1;
    }

    wifi_connect(CONFIG_WIFI_SSID, CONFIG_WIFI_PWD);

    cmd_topic = combine_strings(3, "$oc/devices/", g_username, "/sys/commands/#");
    report_topic = combine_strings(3, "$oc/devices/", g_username, "/sys/properties/report");

    while (1) {
        ret = mqtt_connect();
        if (ret != 0) {
            printf("MQTT connect fail, retry 3s later\r\n");
            osal_msleep(3000);
            continue;
        }

        mqtt_subscribe(cmd_topic);

        while (1) {
            resize = sizeof(MQTT_msg);
            ret = osal_msg_queue_read_copy(g_msg_queue, report_msg, &resize, OSAL_WAIT_FOREVER);
            if (ret != 0) {
                osal_msleep(500);
                continue;
            }

            if (report_msg->msg_type == EN_MSG_REPORT) {
                prc = mqtt_publish(report_topic, report_msg);
                if (prc != MQTTCLIENT_SUCCESS) {
                    printf("publish fail rc=%d, reconnecting...\r\n", prc);
                    break;
                }
            } else if (report_msg->msg_type == EN_MSG_PARS) {
                beep_status = parse_json(report_msg->receive_payload);
                pwm_task(beep_status);
            }
        }

        MQTTClient_disconnect(client, 1000);
        MQTTClient_destroy(&client);
        wifi_connect(CONFIG_WIFI_SSID, CONFIG_WIFI_PWD);
        osal_msleep(2000);
    }

    return ret;
}

void environment_task_entry(void)
{
    MQTT_msg *mqtt_msg;
    environment_msg aht_msg;
    uint32_t tick = 0;
    char line_buf[32];

    mqtt_msg = osal_kmalloc(sizeof(MQTT_msg), 0);
    if (mqtt_msg == NULL) {
        printf("Memory allocation failed\r\n");
        return;
    }
    memset(mqtt_msg, 0, sizeof(MQTT_msg));

    ssd1306_init();
    ssd1306_clear_oled();
    ssd1306_update_screen();

    aht20_init();
    pwm_init();

    while (1) {
        aht20_test_task(&aht_msg);

        if ((aht_msg.temperature != 0) && (aht_msg.humidity != 0)) {
            sprintf(mqtt_msg->temp, "%.2f", aht_msg.temperature);
            sprintf(mqtt_msg->humi, "%.2f", aht_msg.humidity);
            mqtt_msg->msg_type = EN_MSG_REPORT;

            printf("temperature = %s, humidity = %s\r\n", mqtt_msg->temp, mqtt_msg->humi);

            ssd1306_fill(BLACK);
            ssd1306_set_cursor(0, 0);
            sprintf(line_buf, "Temp:%s C", mqtt_msg->temp);
            ssd1306_draw_string(line_buf, g_font_6x8, WHITE);

            ssd1306_set_cursor(0, 16);
            sprintf(line_buf, "Humi:%s %%", mqtt_msg->humi);
            ssd1306_draw_string(line_buf, g_font_6x8, WHITE);
            ssd1306_update_screen();

            tick++;
            if (tick >= REPORT_PERIOD) {
                tick = 0;
                uint32_t ret = osal_msg_queue_write_copy(g_msg_queue, mqtt_msg, sizeof(MQTT_msg), OSAL_WAIT_FOREVER);
                if (ret != 0) {
                    printf("queue write fail: %#x\r\n", ret);
                } else {
                    printf("report queued: %s / %s\r\n", mqtt_msg->temp, mqtt_msg->humi);
                }
            }
        } else {
            printf("aht20 read invalid\r\n");
        }

        osal_msleep(1000);
    }

    osal_kfree(mqtt_msg);
}

static void mqtt_sample_entry(void)
{
    uint32_t ret;
    osal_task *task_handle = NULL;
    osal_task *env_task_handle = NULL;

    uapi_watchdog_disable();

    ret = osal_msg_queue_create("name", MSG_QUEUE_SIZE, &g_msg_queue, 0, sizeof(MQTT_msg));
    if (ret != OSAL_SUCCESS) {
        printf("create queue failure!,error:%x\n", ret);
    }
    printf("create the queue success! queue_id = %d\n", g_msg_queue);

    osal_kthread_lock();

    task_handle = osal_kthread_create((osal_kthread_handler)mqtt_task, 0, "MqttDemoTask", MQTT_STA_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, MQTT_STA_TASK_PRIO);
        osal_kfree(task_handle);
    }

    env_task_handle = osal_kthread_create((osal_kthread_handler)environment_task_entry, 0, "EnvDemoTask", MQTT_STA_TASK_STACK_SIZE);
    if (env_task_handle != NULL) {
        osal_kthread_set_priority(env_task_handle, MQTT_STA_TASK_PRIO);
        osal_kfree(env_task_handle);
    }

    osal_kthread_unlock();
}

app_run(mqtt_sample_entry);
