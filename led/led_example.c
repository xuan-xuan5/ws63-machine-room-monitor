/*
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2023-2023. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "pinctrl.h"
#include "common_def.h"
#include "soc_osal.h"
#include "gpio.h"
#include "hal_gpio.h"
#include "app_init.h"
#include "stdio.h"
#define BLINKY_TASK_STACK_SIZE 0x2000
#define BLINKY_TASK_PRIO       24

/* 你指的 S1 按键 = GPIO8；两个灯一起翻转，保证看得到 */
#define BSP_KEY   8      // 底板 S1 按键（MOSI 那一路）
#define BSP_LED1  7      // 核心板板载灯（blinky 验证过能亮）
#define BSP_LED2  10     // 底板红灯 D1

#define LED_ON   GPIO_LEVEL_HIGH
#define LED_OFF  GPIO_LEVEL_LOW

#define KEY_DEBOUNCE_MS 20
#define SCAN_PERIOD_MS  10

static int led_on   = 0;   /* 初始灭：按一次亮，再按一次灭 */
static int key_last = 1;   /* 上拉，未按下为 1 */

static void led_task_init(void)
{
    /* 两个灯都设为输出、初始灭 */
    uapi_pin_set_mode(BSP_LED1, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(BSP_LED1, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(BSP_LED1, LED_OFF);

    uapi_pin_set_mode(BSP_LED2, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(BSP_LED2, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(BSP_LED2, LED_OFF);

    /* S1 按键：输入 + 上拉（关键！） */
    uapi_pin_set_mode(BSP_KEY, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(BSP_KEY, PIN_PULL_TYPE_UP);
    uapi_gpio_set_dir(BSP_KEY, GPIO_DIRECTION_INPUT);
}

static void *led_task(const char *arg)
{
    unused(arg);
    led_task_init();

    while (1) {
        int key = (int)uapi_gpio_get_val(BSP_KEY);
        if (key == 0 && key_last == 1) {              /* 松开→按下 S1 */
            osal_msleep(KEY_DEBOUNCE_MS);             /* 消抖 20ms */
            if ((int)uapi_gpio_get_val(BSP_KEY) == 0) {/* 二次确认 */
                led_on = !led_on;                     /* 翻转 */
                uapi_gpio_set_val(BSP_LED1, led_on ? LED_ON : LED_OFF);
                uapi_gpio_set_val(BSP_LED2, led_on ? LED_ON : LED_OFF);
                printf("[S1] toggle -> LED %s\r\n", led_on ? "ON" : "OFF");
            }
        }
        key_last = key;
        osal_msleep(SCAN_PERIOD_MS);
    }
    return NULL;
}

static void led_entry(void)
{
    uint32_t ret;
    osal_task *taskid;
    osal_kthread_lock();
    taskid = osal_kthread_create((osal_kthread_handler)led_task, NULL,
                                 "led_task", BLINKY_TASK_STACK_SIZE);
    ret = osal_kthread_set_priority(taskid, BLINKY_TASK_PRIO);
    if (ret != OSAL_SUCCESS) {
        printf("create task1 failed .\n");
    }
    osal_kthread_unlock();
}

/* Run the blinky_entry. */
app_run(led_entry);
