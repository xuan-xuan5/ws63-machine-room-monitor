#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "cJSON.h"
#include "osal_debug.h"
#include "soc_osal.h"
#include "cjson_demo.h"

/* 拼装华为云上报 JSON，数值用数字类型 */
char *make_json(char *service_id, char *temperature, char *humidity)
{
    char *msg = NULL;
    cJSON *root = NULL;
    cJSON *services = NULL;
    cJSON *service = NULL;
    cJSON *properties = NULL;

    root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }

    services = cJSON_CreateArray();
    if (services == NULL) {
        goto EXIT;
    }
    cJSON_AddItemToObject(root, "services", services);

    service = cJSON_CreateObject();
    if (service == NULL) {
        goto EXIT;
    }
    cJSON_AddItemToArray(services, service);
    cJSON_AddStringToObject(service, "service_id", service_id);

    properties = cJSON_CreateObject();
    if (properties == NULL) {
        goto EXIT;
    }
    cJSON_AddItemToObject(service, "properties", properties);

    cJSON_AddNumberToObject(properties, "temperature", atof(temperature));
    cJSON_AddNumberToObject(properties, "humidity", atof(humidity));

    msg = cJSON_PrintUnformatted(root);

EXIT:
    cJSON_Delete(root);
    return msg;
}

/* 解析华为云下发的命令，取出 "ON"/"OFF" 之类的值 */
char *parse_json(char *payload)
{
    static char value_buf[16];
    cJSON *root = NULL;
    cJSON *item = NULL;
    cJSON *value = NULL;
    char *result = NULL;

    if (payload == NULL) {
        return NULL;
    }

    root = cJSON_Parse(payload);
    if (root == NULL) {
        printf("parse_json failed: %s\r\n", payload);
        return NULL;
    }

    item = cJSON_GetObjectItem(root, "paras");
    if (item != NULL) {
        value = cJSON_GetObjectItem(item, "value");
        if (value != NULL && value->valuestring != NULL) {
            result = value->valuestring;
        }
    }

    if (result == NULL) {
        item = cJSON_GetObjectItem(root, "value");
        if (item != NULL && item->valuestring != NULL) {
            result = item->valuestring;
        }
    }

    if (result == NULL) {
        item = cJSON_GetObjectItem(root, "status");
        if (item != NULL && item->valuestring != NULL) {
            result = item->valuestring;
        }
    }

    if (result == NULL) {
        cJSON_Delete(root);
        return NULL;
    }

    snprintf(value_buf, sizeof(value_buf), "%s", result);
    cJSON_Delete(root);

    return value_buf;
}

/* 把多段字符串拼成一个：第一个参数是段数，第二参数起是字符串 */
char *combine_strings(int str_amount, char *str1, ...)
{
    va_list args;
    int len = 0;
    int i;
    char *part = NULL;
    char *result = NULL;

    if (str_amount <= 0) {
        return NULL;
    }

    if (str1 != NULL) {
        len += (int)strlen(str1);
    }

    va_start(args, str1);
    for (i = 1; i < str_amount; i++) {
        part = va_arg(args, char *);
        if (part != NULL) {
            len += (int)strlen(part);
        }
    }
    va_end(args);

    result = (char *)osal_kmalloc(len + 1, 0);
    if (result == NULL) {
        return NULL;
    }
    result[0] = '\0';

    if (str1 != NULL) {
        strcat(result, str1);
    }

    va_start(args, str1);
    for (i = 1; i < str_amount; i++) {
        part = va_arg(args, char *);
        if (part != NULL) {
            strcat(result, part);
        }
    }
    va_end(args);

    return result;
}
