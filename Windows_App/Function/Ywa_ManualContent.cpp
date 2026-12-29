#include "Ywa_ManualContent.h"

namespace Ywa_ManualContent
{
QVector<Ywa_ManualCategory> categories()
{
    QVector<Ywa_ManualCategory> result;

    // ========================================================================
    // 大类一：接收·解析电脑端指令（电脑端 → 下位机）
    // ========================================================================
    {
        Ywa_ManualCategory category;
        category.title = QStringLiteral("接收·解析电脑端指令");
        category.description = QStringLiteral("电脑端 → 下位机：按行接收指令、解析后驱动执行器。默认串口 115200 / 8N1、TCP 8080、UDP 1346 / 1347；文本统一 UTF-8，以 '\\n' 结尾。");

        // --------------------------------------------------------------------
        // 1.1 通用行缓冲与字节序基础
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_RxLine · 通用行缓冲与字节序基础");
            topic.navTitle = QStringLiteral("行缓冲基础");
            topic.summary = QStringLiteral("所有文本指令都按行接收：每收到 1 字节调用 Ywa_RxLinePushByte()，凑齐 '\\n' 自动触发回调。代码内含视频 / 音频帧头要用的大端序辅助函数。");
            topic.codes.append({
                QStringLiteral("Ywa_RxLine.c · 行缓冲 + 大小端辅助（所有例程共用）"),
                QStringLiteral("串口中断、TCP recv、UDP recv 均复用这一个 Ywa_RxLine_t 实例。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_RxLine.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 电脑端 → 下位机：通用行缓冲与大小端字节序基础
 * @details     电脑端所有文本指令均为 UTF-8 编码并以 '\n' 结束（通信面板
 *              发送时自动追加 "\r\n"，调试控件与视觉识别自动追加 '\n'）。
 *              本文件提供与链路无关的行缓冲：串口 / TCP / UDP / 蓝牙 SPP
 *              收到字节后逐字节喂入 Ywa_RxLinePushByte() 即可凑齐一整行。
 *              同时提供大端读写辅助，供后续视频帧与音频包协议使用。
 * @usage       1. 调用 Ywa_RxLineInit(&rx, Ywa_RxFullDispatch) 注册行回调；
 *              2. 在接收中断或 recv 循环中调用 Ywa_RxLinePushByte()；
 *              3. 一次收到多字节时可直接调用 Ywa_RxLinePushBuffer()；
 *              4. 断线重连时调用 Ywa_RxLineReset() 清空残留半帧。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>

/** @brief 单行指令缓冲上限（字节），超出即丢弃并重新同步帧头 */
#define YWA_RX_LINE_MAX                 256U

/** @brief 底层字节发送函数指针：由业务层绑定 UART / TCP / UDP / SPP 发送接口 */
typedef int (*Ywa_WriteFn)(const void *data, uint32_t len);

/** @brief 行回调类型：line 为已剔除 '\r' '\n' 且以 '\0' 结尾的 UTF-8 文本行 */
typedef void (*Ywa_LineHandler)(const char *line);

/** @brief 行接收上下文（每条链路持有一个实例即可） */
typedef struct Ywa_RxLine
{
    char            buf[YWA_RX_LINE_MAX];   /**< 行缓冲 */
    uint32_t        len;                    /**< 当前已写入字节数 */
    Ywa_LineHandler on_line;                /**< 凑齐一整行时调用 */
} Ywa_RxLine_t;

/**
 * @brief  初始化行缓冲并绑定行回调
 * @param  rx      行接收上下文
 * @param  handler 完整行到达时调用的回调函数
 */
static void Ywa_RxLineInit(Ywa_RxLine_t *rx, Ywa_LineHandler handler)
{
    rx->len = 0U;
    rx->on_line = handler;
}

/**
 * @brief  复位行缓冲（断线重连 / 切换链路时调用）
 * @param  rx 行接收上下文
 */
static void Ywa_RxLineReset(Ywa_RxLine_t *rx)
{
    rx->len = 0U;
}

/**
 * @brief  逐字节驱动行缓冲，凑齐 '\n' 时立即分发
 * @param  rx   行接收上下文
 * @param  byte 接收到的原始字节
 * @return 1 = 本字节凑齐了一帧并已分发；0 = 尚未凑齐或为无效帧
 */
static int Ywa_RxLinePushByte(Ywa_RxLine_t *rx, uint8_t byte)
{
    if (byte == (uint8_t)'\n')
    {
        /* Windows 风格 \r\n：剔除行尾 '\r' */
        if (rx->len > 0U && rx->buf[rx->len - 1U] == '\r')
        {
            rx->len--;
        }
        rx->buf[rx->len] = '\0';
        if (rx->on_line != NULL && rx->len > 0U)
        {
            rx->on_line(rx->buf);
            rx->len = 0U;
            return 1;
        }
        rx->len = 0U;
        return 0;
    }
    if (byte == (uint8_t)'\r')
    {
        return 0;   /* 忽略行中孤立回车 */
    }
    if (rx->len + 1U >= YWA_RX_LINE_MAX)
    {
        rx->len = 0U;   /* 超长异常帧：丢弃并等待下一个 '\n' 重新同步 */
        return 0;
    }
    rx->buf[rx->len++] = (char)byte;
    return 0;
}

/**
 * @brief  批量推送接收缓冲区（TCP / UDP 一次 recv 到多个字节时使用）
 * @param  rx   行接收上下文
 * @param  data 接收缓冲区首地址
 * @param  len  接收字节数
 * @return 本次凑齐并分发的完整帧数量
 */
static int Ywa_RxLinePushBuffer(Ywa_RxLine_t *rx, const void *data, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    int frames = 0;
    if (p == NULL)
    {
        return 0;
    }
    for (uint32_t i = 0U; i < len; ++i)
    {
        frames += Ywa_RxLinePushByte(rx, p[i]);
    }
    return frames;
}

/**
 * @brief  空闲超时切帧（仅用于电脑端未勾选「追加换行」的自定义发送场景）
 * @param  rx 行接收上下文
 * @return 1 = 分发了缓冲中的残留帧；0 = 缓冲为空
 */
static int Ywa_RxLineFlush(Ywa_RxLine_t *rx)
{
    if (rx->len == 0U)
    {
        return 0;
    }
    rx->buf[rx->len] = '\0';
    int done = 0;
    if (rx->on_line != NULL)
    {
        rx->on_line(rx->buf);
        done = 1;
    }
    rx->len = 0U;
    return done;
}

/** @brief 写入 16 位大端整数（高字节在前，视频分片头使用） */
static void Ywa_PutBe16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFU);
}

/** @brief 读取 16 位大端整数 */
static uint16_t Ywa_GetBe16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

/** @brief 写入 32 位大端整数（视频长度头、UDP 帧号、音频采样率使用） */
static void Ywa_PutBe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xFFU);
}

/** @brief 读取 32 位大端整数 */
static uint32_t Ywa_GetBe32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 1.2 调试页按键 / 滑动条 samples 指令
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_RxDebug · 调试页按键 / 滑动条指令");
            topic.navTitle = QStringLiteral("调试页指令");
            topic.summary = QStringLiteral("按键默认发送 samples: 1.1, 3.2, -0.6, -0.9；滑动条默认 samples: %, 0, 0，'%' 由电脑端替换为实时数值后发出。下位机取最后一个 ':' 后按逗号拆分即可。");
            topic.codes.append({
                QStringLiteral("Ywa_RxDebug.c · samples 多通道数值解析（一键复制）"),
                QStringLiteral("解析最后一个 ':' 后的逗号/空格分隔数值，直接驱动 PWM / 舵机 / 电机。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_RxDebug.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 电脑端 → 下位机：调试页按键 / 滑动条 samples 指令解析
 * @details     电脑端调试页默认发送格式：
 *                - 按键：  "samples: 1.1, 3.2, -0.6, -0.9\n"
 *                - 滑动条："samples: %, 0, 0\n"（% 由上位机替换为实时数值）
 *              下位机只需取最后一个 ':' 之后的数据区，按逗号 / 空格拆出浮点数，
 *              下标 0..N-1 即对应上位机通道 ch0..ch(N-1)。
 * @usage       1. 调用 Ywa_RxDebugRegister(Ywa_RxDebugOnValues) 注册业务回调；
 *              2. 在 Ywa_RxFullDispatch() 中调用 Ywa_RxDebugParseLine(line)；
 *              3. 在 Ywa_RxDebugOnValues() 中把限幅后的通道值赋给执行器。
 * ============================================================================= */
#include <stdint.h>
#include <stdlib.h>

/** @brief 单帧支持的最大通道数（可按需调整） */
#define YWA_RX_DEBUG_CH_MAX             8

/** @brief 调试数值回调：values[0..count-1] 对应上位机 ch0..ch(count-1) */
typedef void (*Ywa_RxDebugValuesFn)(const float *values, int count);

/** @brief 业务层注册的数值回调 */
static Ywa_RxDebugValuesFn s_ywa_debug_values_cb = NULL;

/**
 * @brief  注册调试数值回调
 * @param  cb 数值到达时调用的业务函数
 */
static void Ywa_RxDebugRegister(Ywa_RxDebugValuesFn cb)
{
    s_ywa_debug_values_cb = cb;
}

/**
 * @brief  将数值文本拆成浮点数组
 * @param  payload   数据区，例如 " 50.0, 0, 0" 或 " 1.1, 3.2, -0.6"
 * @param  values    输出数组
 * @param  max_count 输出数组容量
 * @return 实际解析出的通道数；遇到非数值字段即停止，避免把日志当指令
 */
static int Ywa_RxDebugParseSamples(const char *payload, float *values, int max_count)
{
    int count = 0;
    const char *p = payload;
    while (count < max_count && *p != '\0')
    {
        while (*p == ',' || *p == ' ' || *p == '\t')
        {
            ++p;
        }
        if (*p == '\0')
        {
            break;
        }
        char *end = NULL;
        float v = strtof(p, &end);
        if (end == p)
        {
            break;   /* 非数值字段：停止本次解析 */
        }
        values[count++] = v;
        p = end;
    }
    return count;
}

/**
 * @brief  浮点限幅辅助
 * @param  v     输入值
 * @param  min_v 下限
 * @param  max_v 上限
 * @return 限制在 [min_v, max_v] 区间内的值
 */
static float Ywa_RxDebugClamp(float v, float min_v, float max_v)
{
    if (v < min_v) return min_v;
    if (v > max_v) return max_v;
    return v;
}

/**
 * @brief  解析一行 samples 指令（已由 Ywa_RxLine 去掉 '\r' '\n'）
 * @param  line 完整文本行
 * @return 1 = 已识别并分发；0 = 非数值帧或格式不合法
 */
static int Ywa_RxDebugParseLine(const char *line)
{
    /* 取最后一个 ':' 之后的内容，兼容任意前缀（samples: / FW: / 无前缀） */
    const char *colon = NULL;
    for (const char *p = line; *p != '\0'; ++p)
    {
        if (*p == ':') colon = p;
    }
    const char *payload = (colon != NULL) ? (colon + 1) : line;

    float values[YWA_RX_DEBUG_CH_MAX];
    int count = Ywa_RxDebugParseSamples(payload, values, YWA_RX_DEBUG_CH_MAX);
    if (count <= 0)
    {
        return 0;
    }
    if (s_ywa_debug_values_cb != NULL)
    {
        s_ywa_debug_values_cb(values, count);
    }
    return 1;
}

/**
 * @brief  业务回调示例：ch0 控 PWM 占空比，ch1 / ch2 控双轴舵机
 * @param  values 解析出的通道数值数组
 * @param  count  通道数量
 */
static void Ywa_RxDebugOnValues(const float *values, int count)
{
    if (count >= 1)
    {
        /* 示例：PWM 占空比 0~100%，请按实际硬件量程限幅 */
        float duty = Ywa_RxDebugClamp(values[0], 0.0f, 100.0f);
        /* Ywa_MotorSetPwmDuty(duty); */
        (void)duty;
    }
    if (count >= 3)
    {
        /* 示例：双轴云台角度 -90°~+90° */
        float yaw   = Ywa_RxDebugClamp(values[1], -90.0f, 90.0f);
        float pitch = Ywa_RxDebugClamp(values[2], -90.0f, 90.0f);
        /* Ywa_ServoSetAngle(0, yaw); */
        /* Ywa_ServoSetAngle(1, pitch); */
        (void)yaw;
        (void)pitch;
    }
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 1.3 视觉识别 CLASS 指令
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_RxVision · 视觉识别 CLASS 指令");
            topic.navTitle = QStringLiteral("视觉识别指令");
            topic.summary = QStringLiteral("视觉识别默认发送 CLASS: %（% / %1 = 从 0 起的 YOLO 类别号，%n = 模型名，%c = 置信度）。电脑端已做防抖，下位机按行解析即可。");
            topic.codes.append({
                QStringLiteral("Ywa_RxVision.c · CLASS 编号 / 类别名解析（一键复制）"),
                QStringLiteral("同时兼容 CLASS: 0（编号）与 CLASS: open（自定义类别名）两种下发方式。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_RxVision.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 电脑端 → 下位机：实时视觉识别 CLASS 指令解析
 * @details     电脑端默认模板 "CLASS: %\n"：
 *                - % / %1 替换为 YOLO 类别编号（从 0 开始，对应 data.yaml names）；
 *                - %c 替换为置信度百分比整数；
 *                - %n 替换为模型名称；
 *                - 也可为某个类别配置自定义文本，如 "CLASS: open\n"。
 *              电脑端已做 4 帧稳定判定、1800ms 同目标冷却与 20 帧无目标复位，
 *              因此下位机直接按行分发即可；本文件另附下位机侧稳定判定辅助。
 * @usage       1. 在 Ywa_RxFullDispatch() 中调用 Ywa_RxVisionParseLine(line)；
 *              2. 在 Ywa_RxVisionDispatchId() 中按类别编号写业务动作；
 *              3. 在 Ywa_RxVisionDispatchName() 中按类别名写业务动作。
 * ============================================================================= */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/** @brief 下位机侧稳定判定所需的连续相同类别帧数（与电脑端默认一致） */
#define YWA_RX_VISION_STABLE_FRAMES     4

/** @brief 类别编号动作回调：class_id 从 0 开始，与 YOLO data.yaml names 一致 */
typedef void (*Ywa_RxVisionIdFn)(int class_id, int confidence_percent);

/**
 * @brief  按类别编号分发动作（默认 CLASS: %\n 走这里）
 * @param  class_id            YOLO 类别编号（0 起）
 * @param  confidence_percent  置信度百分比；若模板未用 %c 则传 -1
 */
static void Ywa_RxVisionDispatchId(int class_id, int confidence_percent)
{
    switch (class_id)
    {
    case 0:
        /* Ywa_ActionClass0();  例如：抓取 */
        break;
    case 1:
        /* Ywa_ActionClass1();  例如：放行 */
        break;
    case 2:
        /* Ywa_ActionClass2();  例如：报警 */
        break;
    default:
        break;
    }
    (void)confidence_percent;
}

/**
 * @brief  按自定义类别名分发动作（CLASS: open\n 走这里）
 * @param  name 以 '\0' 结尾的类别名文本
 * @return 1 = 命中已定义类别；0 = 未识别
 */
static int Ywa_RxVisionDispatchName(const char *name)
{
    if (strcmp(name, "open") == 0)
    {
        /* Ywa_DoorOpen(); */
        return 1;
    }
    if (strcmp(name, "close") == 0)
    {
        /* Ywa_DoorClose(); */
        return 1;
    }
    return 0;
}

/**
 * @brief  解析一行 CLASS 指令（已去掉 '\r' '\n'）
 * @param  line 完整文本行，例如 "CLASS: 0" 或 "CLASS: open" 或 "CLASS: 0 95"
 * @return 1 = 已识别并分发；0 = 非 CLASS 帧
 */
static int Ywa_RxVisionParseLine(const char *line)
{
    /* 匹配前缀 "CLASS"（大小写不敏感） */
    const char *p = line;
    const char *prefix = "CLASS";
    for (int i = 0; i < 5; ++i)
    {
        char a = p[i];
        char b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    const char *payload = p + 5;
    if (*payload == ':') ++payload;
    while (*payload == ' ' || *payload == '\t') ++payload;
    if (*payload == '\0') return 0;

    /* 情况 1：纯数字开头 —— 默认 CLASS: <编号> 或 CLASS: <编号> <置信度> */
    char *end = NULL;
    long class_id = strtol(payload, &end, 10);
    if (end != payload)
    {
        const char *q = end;
        while (*q == ' ' || *q == '\t') ++q;
        int confidence = -1;
        if (*q != '\0')
        {
            confidence = atoi(q);   /* 模板 "CLASS: %1 %c" 的第二段 */
        }
        Ywa_RxVisionDispatchId((int)class_id, confidence);
        return 1;
    }

    /* 情况 2：自定义类别名 —— "CLASS: open" */
    return Ywa_RxVisionDispatchName(payload);
}

/**
 * @brief  下位机侧可选稳定判定：连续 N 帧识别到同一类别才触发一次
 * @param  last_id     上一次稳定类别（-1 表示无）
 * @param  cur_id      本帧类别（0 起；-1 表示无目标）
 * @param  stable_cnt  连续帧计数（由调用方保存）
 * @return 1 = 本帧产生新的稳定类别；0 = 尚未稳定
 */
static int Ywa_RxVisionIsStable(int *last_id, int cur_id, int *stable_cnt)
{
    if (cur_id < 0)
    {
        *stable_cnt = 0;
        return 0;
    }
    if (*last_id == cur_id)
    {
        (*stable_cnt)++;
    }
    else
    {
        *last_id = cur_id;
        *stable_cnt = 1;
    }
    if (*stable_cnt == YWA_RX_VISION_STABLE_FRAMES)
    {
        return 1;   /* 仅在刚达到阈值的那一帧触发一次 */
    }
    return 0;
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 1.4 完整统一下行分发器
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_RxFull · 完整统一下行分发器（推荐）");
            topic.navTitle = QStringLiteral("统一下行分发");
            topic.summary = QStringLiteral("注册 Ywa_RxLineInit(&rx, Ywa_RxFullDispatch) 后，串口 / TCP / UDP / 蓝牙收字节统一喂入行缓冲，一次兼容全部下行指令。");
            topic.codes.append({
                QStringLiteral("Ywa_RxFull.c · 一行接入全部下行协议（一键复制）"),
                QStringLiteral("依赖 Ywa_RxLine.c、Ywa_RxDebug.c、Ywa_RxVision.c；按需继续扩展 else if 分支。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_RxFull.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 电脑端 → 下位机：完整下行指令分发器
 * @details     统一接收电脑端调试页控件、实时视觉识别以及通信面板下发的文本指令，
 *              按 "命令名:数据区" 拆分并分发。默认支持：
 *                - samples: ...  调试页按键 / 滑动条多通道数值
 *                - CLASS: ...    实时视觉识别类别编号 / 类别名
 *                - PING / AT     自定义心跳与握手
 *                - SET_MOTOR: ... 自定义电机指令示例
 * @usage       1. 初始化时调用 Ywa_RxFullInit() 注册行缓冲与调试回调；
 *              2. 各链路收到字节后调用 Ywa_RxLinePushByte() 或 Ywa_RxLinePushBuffer()；
 *              3. 在 Ywa_RxFullDispatch() 中继续追加自己的指令分支。
 * ============================================================================= */
#include <stdint.h>
#include <string.h>
#include <ctype.h>
/* 依赖 Ywa_RxLine.c 的 Ywa_RxLine_t / Ywa_RxLineInit() 与 Ywa_RxDebug.c 的
 * Ywa_RxDebugValuesFn / Ywa_RxDebugRegister() / Ywa_RxDebugParseLine()，
 * 建议把前三个文件的公共类型整理到 ywa_rx.h 后在此包含。 */

/** @brief 行分发函数前置声明（供 Ywa_RxFullInit 注册回调） */
static void Ywa_RxFullDispatch(const char *line);

/** @brief 全局行接收实例（各链路接入文件通过 extern 引用同一个实例） */
Ywa_RxLine_t s_ywa_rx_line;

/**
 * @brief  初始化下行接收框架
 * @param  on_values 调试数值回调（可为 NULL）
 */
static void Ywa_RxFullInit(Ywa_RxDebugValuesFn on_values)
{
    Ywa_RxDebugRegister(on_values);
    Ywa_RxLineInit(&s_ywa_rx_line, Ywa_RxFullDispatch);
}

/** @brief 判断字符串是否以给定前缀开头（忽略大小写） */
static int Ywa_RxFullStartsWithCi(const char *s, const char *prefix)
{
    size_t n = strlen(prefix);
    for (size_t i = 0U; i < n; ++i)
    {
        int a = tolower((unsigned char)s[i]);
        int b = tolower((unsigned char)prefix[i]);
        if (a != b) return 0;
    }
    return 1;
}

/**
 * @brief  完整行分发入口：作为 Ywa_RxLineInit 的回调使用
 * @param  line 以 '\0' 结尾的文本行（已去掉 '\r' '\n'）
 */
static void Ywa_RxFullDispatch(const char *line)
{
    /* 取最后一个 ':' 拆分命令名与数据区，与上位机解析习惯保持一致 */
    const char *colon = NULL;
    for (const char *p = line; *p != '\0'; ++p)
    {
        if (*p == ':') colon = p;
    }
    char cmd[32] = {0};
    const char *payload = "";
    if (colon != NULL)
    {
        size_t len = (size_t)(colon - line);
        if (len >= sizeof(cmd)) len = sizeof(cmd) - 1U;
        memcpy(cmd, line, len);
        cmd[len] = '\0';
        while (len > 0U && cmd[len - 1U] == ' ') cmd[--len] = '\0';
        payload = colon + 1;
    }
    else
    {
        strncpy(cmd, line, sizeof(cmd) - 1U);
    }

    if (Ywa_RxFullStartsWithCi(cmd, "samples"))
    {
        /* 调试页按键 / 滑动条 */
        Ywa_RxDebugParseLine(line);
    }
    else if (Ywa_RxFullStartsWithCi(cmd, "CLASS"))
    {
        /* 实时视觉识别 */
        Ywa_RxVisionParseLine(line);
    }
    else if (strcmp(cmd, "PING") == 0 || strcmp(cmd, "AT") == 0)
    {
        /* 自定义心跳 / 握手：直接回复一行 OK */
        const char *ok = "OK\n";
        /* Ywa_WriteFn write_fn = ...;  write_fn(ok, (uint32_t)strlen(ok)); */
        (void)ok;
    }
    else if (Ywa_RxFullStartsWithCi(cmd, "SET_MOTOR"))
    {
        /* 自定义指令示例："SET_MOTOR: 100, -50" */
        float values[2];
        int count = Ywa_RxDebugParseSamples(payload, values, 2);
        if (count >= 2)
        {
            /* Ywa_MotorSetSpeed((int)values[0], (int)values[1]); */
        }
    }
    /* 继续 else if 添加你的业务指令 */
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 1.5 各链路下行接收接入
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_RxLink · 串口 / TCP / UDP / 蓝牙接入");
            topic.navTitle = QStringLiteral("链路接入");
            topic.summary = QStringLiteral("串口 115200 / 8N1 单字节中断；TCP 下位机作客户端连电脑端 8080；UDP 下位机监听 1346、发往 1347；蓝牙 SPP 透传模块直接复用串口例程。");
            topic.codes.append({
                QStringLiteral("Ywa_RxLinkSerial.c · STM32 HAL 串口中断接收"),
                QStringLiteral("USART1 示例；每收到 1 字节喂入 Ywa_RxLinePushByte()，自动触发 Ywa_RxFullDispatch()。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_RxLinkSerial.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 电脑端 → 下位机：STM32 HAL UART 中断收发接入
 * @details     电脑端「串口配置」默认 115200 / 8N1 / 无流控，请与 MCU 保持一致。
 *              串口为字节流，采用单字节接收中断逐字节喂入行缓冲；
 *              数据量大时可改为 IDLE + DMA，把收到的一整块数据传给
 *              Ywa_RxLinePushBuffer(&s_ywa_rx_line, buf, len)。
 * @usage       1. 在 main() 中调用 Ywa_RxLinkSerialInit()；
 *              2. 实现 Ywa_RxLinkSerialWrite() 绑定的硬件发送；
 *              3. HAL_UART_RxCpltCallback() 自动把字节送进行解析框架。
 * ============================================================================= */
#include "main.h"
#include <stdint.h>
#include <stddef.h>
/* 依赖 Ywa_RxLine.c / Ywa_RxFull.c 的行缓冲与全局分发实例 */

extern UART_HandleTypeDef huart1;
extern Ywa_RxLine_t s_ywa_rx_line;   /**< 由 Ywa_RxFull.c 定义 */
static uint8_t s_ywa_uart_byte = 0U;

/**
 * @brief  初始化串口下行接收（需先调用 Ywa_RxFullInit）
 */
static void Ywa_RxLinkSerialInit(void)
{
    Ywa_RxLineReset(&s_ywa_rx_line);
    (void)HAL_UART_Receive_IT(&huart1, &s_ywa_uart_byte, 1U);
}

/**
 * @brief  底层字节发送：供 Ywa_WriteFn 与上行 FireWater / KeyValue 例程调用
 * @param  data 待发送缓冲区
 * @param  len  待发送字节数
 * @return 0 = 成功；-1 = 失败
 */
int Ywa_RxLinkSerialWrite(const void *data, uint32_t len)
{
    HAL_StatusTypeDef st = HAL_UART_Transmit(&huart1, (uint8_t *)data, (uint16_t)len, 100U);
    return (st == HAL_OK) ? 0 : -1;
}

/**
 * @brief  UART 接收完成回调：逐字节喂入行缓冲并重启下一字节中断
 * @param  huart UART 句柄
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        (void)Ywa_RxLinePushByte(&s_ywa_rx_line, s_ywa_uart_byte);
        (void)HAL_UART_Receive_IT(huart, &s_ywa_uart_byte, 1U);
    }
}
)YWA")
            });
            topic.codes.append({
                QStringLiteral("Ywa_RxLinkNet.c · TCP 客户端与 UDP 监听（POSIX / lwIP）"),
                QStringLiteral("同一份下行解析框架同时服务 TCP 字节流与 UDP 数据报；蓝牙 SPP 透传模块直接复用串口例程。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_RxLinkNet.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 电脑端 → 下位机：TCP / UDP 网络链路接收接入
 * @details     POSIX sockets 示例；lwIP 下把头文件换成 <lwip/sockets.h> 即可。
 *              TCP 客户端连接电脑端「TCP 服务端」默认端口 8080；
 *              UDP 下位机监听电脑端「远程端口」默认 1346，发往电脑端「本地端口」默认 1347。
 *              蓝牙 SPP 透传模块在 MCU 端表现为普通 UART，直接复用 Ywa_RxLinkSerial.c。
 * @usage       1. 按实际网络修改 PC_IP 与端口宏；
 *              2. TCP 与 UDP 二选一或同时运行，收到数据后调用对应 Poll 函数；
 *              3. 上行发送函数见大类二的 Ywa_TxVideo.c / Ywa_TxAudio.c。
 * ============================================================================= */
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <stdint.h>
#include <string.h>
/* 依赖 Ywa_RxLine.c / Ywa_RxFull.c 的行缓冲与全局分发实例 */

extern Ywa_RxLine_t s_ywa_rx_line;   /**< 由 Ywa_RxFull.c 定义 */

/** @brief 电脑端 IP，请改为「mainwindow / 配置页」显示的本地 IP */
#define YWA_PC_IP               "192.168.1.100"
/** @brief 电脑端 TCP 服务端默认端口 */
#define YWA_PC_TCP_PORT         8080
/** @brief 电脑端「本地端口」：下位机 UDP 发往这里 */
#define YWA_PC_UDP_RECV_PORT    1347
/** @brief 电脑端「远程端口」：下位机 UDP 监听这里 */
#define YWA_LOCAL_UDP_PORT      1346

static int s_ywa_tcp_fd = -1;
static int s_ywa_udp_fd = -1;
static struct sockaddr_in s_ywa_pc_udp_addr;

/**
 * @brief  作为 TCP 客户端连接电脑端 TCP 服务端
 * @return 0 = 成功；-1 = 失败
 */
static int Ywa_RxLinkTcpConnect(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_in server;
    memset(&server, 0, sizeof(server));
    server.sin_family = AF_INET;
    server.sin_port = htons(YWA_PC_TCP_PORT);
    if (inet_pton(AF_INET, YWA_PC_IP, &server.sin_addr) != 1)
    {
        close(fd);
        return -1;
    }
    if (connect(fd, (struct sockaddr *)&server, sizeof(server)) != 0)
    {
        close(fd);
        return -1;
    }
    s_ywa_tcp_fd = fd;
    Ywa_RxLineReset(&s_ywa_rx_line);
    return 0;
}

/**
 * @brief  TCP 接收轮询：把收到的字节流逐段喂入行缓冲
 * @param  buf   临时接收缓冲区
 * @param  size  缓冲区大小
 * @return 0 = 正常；-1 = 连接断开或出错
 */
static int Ywa_RxLinkTcpPoll(uint8_t *buf, uint32_t size)
{
    int n = (int)recv(s_ywa_tcp_fd, buf, size, 0);
    if (n <= 0)
    {
        close(s_ywa_tcp_fd);
        s_ywa_tcp_fd = -1;
        return -1;
    }
    (void)Ywa_RxLinePushBuffer(&s_ywa_rx_line, buf, (uint32_t)n);
    return 0;
}

/**
 * @brief  初始化 UDP 套接字：绑定 1346，记录电脑端 1347 目标地址
 * @return 0 = 成功；-1 = 失败
 */
static int Ywa_RxLinkUdpInit(void)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_in local;
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(YWA_LOCAL_UDP_PORT);
    if (bind(fd, (struct sockaddr *)&local, sizeof(local)) != 0)
    {
        close(fd);
        return -1;
    }

    memset(&s_ywa_pc_udp_addr, 0, sizeof(s_ywa_pc_udp_addr));
    s_ywa_pc_udp_addr.sin_family = AF_INET;
    s_ywa_pc_udp_addr.sin_port = htons(YWA_PC_UDP_RECV_PORT);
    if (inet_pton(AF_INET, YWA_PC_IP, &s_ywa_pc_udp_addr.sin_addr) != 1)
    {
        close(fd);
        return -1;
    }
    s_ywa_udp_fd = fd;
    Ywa_RxLineReset(&s_ywa_rx_line);
    return 0;
}

/**
 * @brief  UDP 数据报发送底层函数：供 Ywa_TxVideo.c / Ywa_TxAudio.c 调用
 * @param  data 待发送缓冲区
 * @param  len  待发送长度
 * @return 0 = 成功；-1 = 失败
 */
int Ywa_RxLinkUdpSend(const void *data, uint32_t len)
{
    int n = (int)sendto(s_ywa_udp_fd, data, len, 0,
                        (struct sockaddr *)&s_ywa_pc_udp_addr, sizeof(s_ywa_pc_udp_addr));
    return (n < 0) ? -1 : 0;
}

/**
 * @brief  UDP 接收轮询：每次读取一个数据报并喂入行缓冲
 * @param  buf   临时接收缓冲区（建议 >= 1500 字节）
 * @param  size  缓冲区大小
 * @return >=0 = 本次处理字节数；-1 = 出错
 */
static int Ywa_RxLinkUdpPoll(uint8_t *buf, uint32_t size)
{
    int n = (int)recvfrom(s_ywa_udp_fd, buf, size, 0, NULL, NULL);
    if (n <= 0) return -1;
    (void)Ywa_RxLinePushBuffer(&s_ywa_rx_line, buf, (uint32_t)n);
    return n;
}
)YWA")
            });
            category.topics.append(topic);
        }

        result.append(category);
    }

    // ========================================================================
    // 大类二：发送·上传数据到上位机（下位机 → 电脑端）
    // ========================================================================
    {
        Ywa_ManualCategory category;
        category.title = QStringLiteral("发送·上传数据到上位机");
        category.description = QStringLiteral("下位机 → 电脑端：按格式发送，调试页波形 / 3D 与视频流页即可识别。多字节整数一律大端序，文本行以 '\\n' 结尾。");

        // --------------------------------------------------------------------
        // 2.1 FireWater 多通道上传（默认格式）
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_TxFireWater · 默认多通道数值帧");
            topic.navTitle = QStringLiteral("FireWater 帧");
            topic.summary = QStringLiteral("默认格式 <任意前缀>:ch0,ch1,ch2,...，逗号 / 空格分隔，数值必须可解析。前 3 通道默认驱动 3D 的 X / Y / Z 角度，建议 10~50ms 周期发送。");
            topic.codes.append({
                QStringLiteral("Ywa_TxFireWater.c · FireWater 多通道上传（一键复制）"),
                QStringLiteral("把 Ywa_TxFireWaterWrite() 换成 HAL_UART_Transmit / send / sendto 即可直接使用。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_TxFireWater.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（PC / 手机）：FireWater 多通道上传例程
 * @details     对应电脑端调试页「数据格式 = FireWater 多通道」（默认）。
 *              上行单行格式："<前缀>:v0,v1,v2,...\n"，例如
 *                "samples: 12.500, -3.200, 45.000\n"
 *              电脑端取最后一个 ':' 之后的内容，逗号 / 空格分隔并全部按
 *              double 解析；前 3 通道默认绑定 3D 视图 X / Y / Z 角度。
 *              非有限数（NaN / Inf）会让整帧被丢弃，因此发送前先校验。
 * @usage       1. 在 Ywa_TxFireWaterWrite() 中接入你的底层发送函数；
 *              2. 周期调用 Ywa_TxFireWaterSendChannels(values, count)；
 *              3. 若需驱动 3D，把 roll/pitch/yaw 放数组前 3 位即可。
 * @note        若使用 newlib-nano 且 snprintf 的 %f 未生效，请在链接选项
 *              增加 -u _printf_float，或自行实现定点转字符串。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/** @brief 单帧文本缓冲上限（字节），须大于「前缀 + 全部通道数值 + \r\n」 */
#define YWA_TX_FIREWATER_FRAME_MAX      256U
/** @brief 单帧支持的最大通道数 */
#define YWA_TX_FIREWATER_CH_MAX         32
/** @brief 默认帧前缀，电脑端只取最后一个 ':' 之后的内容 */
#define YWA_TX_FIREWATER_DEFAULT_PREFIX "Ywa"

/**
 * @brief  底层字节发送函数：按实际链路替换为 HAL / LL / send / sendto
 * @param  data 待发送缓冲区首地址
 * @param  len  待发送字节数
 * @return 实际成功发送字节数；失败返回 0 或负值
 * @note   STM32 HAL 示例：
 *         HAL_UART_Transmit(&huart1, (uint8_t *)data, (uint16_t)len, 100);
 */
static int Ywa_TxFireWaterWrite(const void *data, uint32_t len)
{
    /* 示例：直接转发到已绑定的底层写函数（见 Ywa_RxLinkSerial.c / Ywa_RxLinkNet.c） */
    extern int Ywa_RxLinkSerialWrite(const void *data, uint32_t len);
    return Ywa_RxLinkSerialWrite(data, len);
}

/**
 * @brief  判断 double 是否为有限数值（不依赖 math.h，避免嵌入式 -lm 负担）
 * @param  v 待检查数值
 * @return 1 = 有限数值；0 = NaN 或 ±Inf
 */
static int Ywa_TxFireWaterIsFinite(double v)
{
    return (v == v) && (v < 1.0e300) && (v > -1.0e300);
}

/**
 * @brief  组装并发送一帧 FireWater 多通道数据
 * @param  prefix 帧前缀（NULL 时使用 "Ywa"）；例如 "samples" 发出 "samples: ..."
 * @param  values 通道数值数组，values[0] → ch0，values[1] → ch1 ...
 * @param  count  通道数量，范围 1 ~ YWA_TX_FIREWATER_CH_MAX
 * @return 实际发送字节数；参数非法、包含非有限数或底层发送失败返回 0
 */
static int Ywa_TxFireWaterSendFrame(const char *prefix,
                                    const double *values, int count)
{
    if (values == NULL || count <= 0 || count > YWA_TX_FIREWATER_CH_MAX)
    {
        return 0;
    }
    for (int i = 0; i < count; ++i)
    {
        if (!Ywa_TxFireWaterIsFinite(values[i]))
        {
            return 0;   /* 避免 nan / inf 让电脑端丢弃整帧 */
        }
    }

    char line[YWA_TX_FIREWATER_FRAME_MAX];
    int pos = snprintf(line, sizeof(line), "%s:",
                       (prefix != NULL && prefix[0] != '\0')
                           ? prefix : YWA_TX_FIREWATER_DEFAULT_PREFIX);
    if (pos < 0 || (size_t)pos >= sizeof(line))
    {
        return 0;
    }
    for (int i = 0; i < count; ++i)
    {
        int w = snprintf(line + pos, sizeof(line) - (size_t)pos,
                         "%s%.3f", (i == 0) ? " " : ", ", values[i]);
        if (w <= 0 || (size_t)pos + (size_t)w + 2U >= sizeof(line))
        {
            return 0;   /* 缓冲不足，宁可不发半帧 */
        }
        pos += w;
    }
    line[pos++] = '\n';
    line[pos]   = '\0';
    return Ywa_TxFireWaterWrite(line, (uint32_t)pos);
}

/**
 * @brief  使用默认前缀 "Ywa" 发送多通道数据（常用入口）
 * @param  values 通道数值数组
 * @param  count  通道数量
 * @return 实际发送字节数；0 表示失败
 */
static int Ywa_TxFireWaterSendChannels(const double *values, int count)
{
    return Ywa_TxFireWaterSendFrame(NULL, values, count);
}

/**
 * @brief  发送 3 通道姿态帧：同时驱动波形图 ch0~ch2 与 3D 视图 X/Y/Z
 * @param  roll_deg   横滚角（度）
 * @param  pitch_deg  俯仰角（度）
 * @param  yaw_deg    偏航角（度）
 * @return 实际发送字节数；0 表示失败
 */
static int Ywa_TxFireWaterSendAttitude(double roll_deg, double pitch_deg, double yaw_deg)
{
    double values[3] = { roll_deg, pitch_deg, yaw_deg };
    return Ywa_TxFireWaterSendFrame("samples", values, 3);
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 2.2 KeyValue 命名通道上传
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_TxKeyValue · 命名键值对帧");
            topic.navTitle = QStringLiteral("KeyValue 帧");
            topic.summary = QStringLiteral("格式 ch0=1.1,ch1=3.2，通道名会显示在波形图图例。使用前需在电脑端调试页把「数据格式」切到 KeyValue。");
            topic.codes.append({
                QStringLiteral("Ywa_TxKeyValue.c · 命名通道键值对上传（一键复制）"),
                QStringLiteral("通道名限英文字母/数字/下划线，不含 '='、逗号、分号与空格。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_TxKeyValue.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（PC / 手机）：KeyValue 键值对上传例程
 * @details     对应电脑端调试页「数据格式 = KeyValue 键值对」。
 *              上行单行格式："ch0=1.100,ch1=3.200\n" 或 "roll=12.5,pitch=-3.2\n"。
 *              电脑端按 '=' 拆分通道名与数值，通道名首次出现时自动建通道，
 *              同一帧未出现的通道自动补 0。通道名不得包含 '='、','、';' 与空白。
 * @usage       1. 在 Ywa_TxKeyValueWrite() 中接入底层发送函数；
 *              2. 定义 Ywa_TxChannel_t 数组并调用 Ywa_TxKeyValueSendFrame()；
 *              3. 电脑端调试页切换为 KeyValue 格式即可看到命名图例。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

/** @brief 单帧文本缓冲上限（字节） */
#define YWA_TX_KEYVALUE_FRAME_MAX       256U
/** @brief 单帧最大通道数量 */
#define YWA_TX_KEYVALUE_CH_MAX          32
/** @brief 单个通道名最大长度（不含结尾 '\0'） */
#define YWA_TX_KEYVALUE_NAME_MAX        24

/** @brief 单个命名上传通道描述 */
typedef struct Ywa_TxChannel
{
    const char *name;   /**< 通道名，例如 "roll" / "temperature" */
    double      value;  /**< 通道数值 */
} Ywa_TxChannel_t;

/**
 * @brief  底层字节发送函数：按实际链路替换
 * @param  data 待发送缓冲区
 * @param  len  待发送字节数
 * @return 实际成功发送字节数；失败返回 0 或负值
 */
static int Ywa_TxKeyValueWrite(const void *data, uint32_t len)
{
    extern int Ywa_RxLinkSerialWrite(const void *data, uint32_t len);
    return Ywa_RxLinkSerialWrite(data, len);
}

/**
 * @brief  校验通道名是否合法（长度、非空、不含分隔符与 '='）
 * @param  name 通道名
 * @return 1 = 合法；0 = 非法
 */
static int Ywa_TxKeyValueValidName(const char *name)
{
    if (name == NULL) return 0;
    size_t len = 0U;
    while (name[len] != '\0')
    {
        char c = name[len];
        if (c == '=' || c == ',' || c == ';' || c == ' ' || c == '\t' || c == '\r' || c == '\n')
        {
            return 0;
        }
        if (++len >= YWA_TX_KEYVALUE_NAME_MAX) return 0;
    }
    return (len > 0U) ? 1 : 0;
}

/**
 * @brief  判断 double 是否为有限数值（不依赖 math.h）
 * @param  v 待检查数值
 * @return 1 = 有限；0 = NaN 或 ±Inf
 */
static int Ywa_TxKeyValueIsFinite(double v)
{
    return (v == v) && (v < 1.0e300) && (v > -1.0e300);
}

/**
 * @brief  组装并发送一帧 KeyValue 命名通道数据
 * @param  channels 通道数组
 * @param  count    通道数量（1 ~ YWA_TX_KEYVALUE_CH_MAX）
 * @return 实际发送字节数；参数非法或底层发送失败返回 0
 */
static int Ywa_TxKeyValueSendFrame(const Ywa_TxChannel_t *channels, int count)
{
    if (channels == NULL || count <= 0 || count > YWA_TX_KEYVALUE_CH_MAX)
    {
        return 0;
    }
    char line[YWA_TX_KEYVALUE_FRAME_MAX];
    int pos = 0;
    for (int i = 0; i < count; ++i)
    {
        if (!Ywa_TxKeyValueValidName(channels[i].name) ||
            !Ywa_TxKeyValueIsFinite(channels[i].value))
        {
            return 0;
        }
        int w = snprintf(line + pos, sizeof(line) - (size_t)pos - 2U,
                         "%s%s=%.3f", (i == 0) ? "" : ",",
                         channels[i].name, channels[i].value);
        if (w <= 0 || (size_t)pos + (size_t)w + 2U >= sizeof(line))
        {
            return 0;   /* 缓冲不足，避免发出半帧 */
        }
        pos += w;
    }
    line[pos++] = '\n';
    line[pos]   = '\0';
    return Ywa_TxKeyValueWrite(line, (uint32_t)pos);
}

/**
 * @brief  调用示例：上传横滚 / 俯仰 / 偏航与温度
 */
static void Ywa_TxKeyValueExample(void)
{
    const Ywa_TxChannel_t ch[] = {
        { "roll",        12.5 },
        { "pitch",       -3.2 },
        { "yaw",         45.0 },
        { "temperature", 26.8 }
    };
    /* 电脑端收到：roll=12.500,pitch=-3.200,yaw=45.000,temperature=26.800 */
    (void)Ywa_TxKeyValueSendFrame(ch, (int)(sizeof(ch) / sizeof(ch[0])));
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 2.3 TCP / UDP 视频帧上传
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_TxVideo · TCP 长度帧与 UDP YV 分片");
            topic.navTitle = QStringLiteral("视频帧上传");
            topic.summary = QStringLiteral("TCP 发 [4 字节大端长度 + JPEG]；UDP 发 'YV' 10 字节分片头（帧号 4B + 分片号 2B + 总数 2B），单片 ≤1200B，目标为电脑端 UDP 本地端口 1347。");
            topic.codes.append({
                QStringLiteral("Ywa_TxVideo.c · TCP JPEG 帧 + UDP YV 分片（一键复制）"),
                QStringLiteral("两份发送函数共用 Ywa_PutBe16 / Ywa_PutBe32；底层发送替换为你的 socket 接口。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_TxVideo.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（PC）：TCP / UDP JPEG 视频帧上传例程
 * @details     电脑端「实时视频流」与调试页「流媒体」控件接收 JPEG 帧：
 *              1) TCP 帧包：[len(4B 大端)] + [JPEG(len 字节)]；
 *              2) UDP 分片：10 字节 YV 头 + 分片载荷（<=1200B），
 *                 'Y''V'(2) + frameId(4B) + fragIndex(2B) + fragTotal(2B)。
 *                 UDP 切片对象是完整 TCP 帧包（含 4 字节长度头），
 *                 电脑端按 frameId 重组为帧包后再解码显示。
 *              所有视频帧二进制数据不要混入文本行解析。
 * @usage       1. TCP：调用 Ywa_TxVideoTcpSendJpeg(fd, jpeg, len)；
 *              2. UDP：调用 Ywa_TxVideoUdpSendJpeg(jpeg, len)，底层由
 *                 Ywa_RxLinkUdpSend() 发往电脑端本地端口（默认 1347）；
 *              3. jpeg 必须是完整 JPEG（FF D8 ... FF D9）。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>   /* lwIP 下用 <lwip/sockets.h> */

/** @brief UDP 单片最大载荷（字节），避免超过常见 1500 MTU */
#define YWA_TX_VIDEO_UDP_PAYLOAD_MAX    1200U
/** @brief UDP YV 帧头长度（字节） */
#define YWA_TX_VIDEO_YV_HEADER_SIZE     10U

/** @brief 当前 UDP 视频帧序号（从 1 开始递增，0 保留） */
static uint32_t s_ywa_video_frame_id = 0U;

/**
 * @brief  底层 UDP 数据报发送函数：由业务层绑定到实际 socket
 * @param  data 待发送缓冲区
 * @param  len  待发送字节数
 * @return 0 = 成功；-1 = 失败
 */
extern int Ywa_RxLinkUdpSend(const void *data, uint32_t len);

/**
 * @brief  TCP 可靠写满全部字节（send 可能只写入一部分）
 * @param  fd  已连接的 TCP socket
 * @param  buf 待发送缓冲区
 * @param  len 待发送字节数
 * @return 0 = 成功；-1 = 对端断开或出错
 */
static int Ywa_TxVideoWriteAll(int fd, const uint8_t *buf, uint32_t len)
{
    uint32_t sent = 0U;
    while (sent < len)
    {
        int n = (int)send(fd, buf + sent, (size_t)(len - sent), 0);
        if (n <= 0) return -1;
        sent += (uint32_t)n;
    }
    return 0;
}

/**
 * @brief  TCP 发送一帧 JPEG：[4 字节大端长度] + [JPEG]
 * @param  fd    已连接的 TCP socket
 * @param  jpeg  完整 JPEG 数据首地址
 * @param  len   JPEG 字节数
 * @return 0 = 成功；-1 = 发送失败
 */
static int Ywa_TxVideoTcpSendJpeg(int fd, const uint8_t *jpeg, uint32_t len)
{
    uint8_t hdr[4];
    Ywa_PutBe32(hdr, len);
    if (Ywa_TxVideoWriteAll(fd, hdr, sizeof(hdr)) != 0) return -1;
    return Ywa_TxVideoWriteAll(fd, jpeg, len);
}

/**
 * @brief  UDP 自动分片发送一帧 JPEG（YV 10 字节头）
 * @param  jpeg 完整 JPEG 数据首地址
 * @param  len  JPEG 字节数
 * @return 0 = 成功；-1 = 参数非法、分片过多或底层发送失败
 * @note   第 0 片起始的 4 字节为帧包总长度，随后紧跟 JPEG 前段；
 *         其余分片直接续传 JPEG 剩余字节。
 */
static int Ywa_TxVideoUdpSendJpeg(const uint8_t *jpeg, uint32_t len)
{
    if (jpeg == NULL || len == 0U) return -1;

    uint32_t packet_len = len + 4U;   /* 帧包 = 4 字节长度 + JPEG */
    uint32_t total = (packet_len + YWA_TX_VIDEO_UDP_PAYLOAD_MAX - 1U) /
                     YWA_TX_VIDEO_UDP_PAYLOAD_MAX;
    if (total == 0U || total > 8192U) return -1;   /* 单帧最多 8192 片 */

    if (++s_ywa_video_frame_id == 0U) s_ywa_video_frame_id = 1U;

    uint8_t datagram[YWA_TX_VIDEO_YV_HEADER_SIZE + YWA_TX_VIDEO_UDP_PAYLOAD_MAX];
    datagram[0] = 'Y';
    datagram[1] = 'V';
    Ywa_PutBe32(datagram + 2, s_ywa_video_frame_id);

    for (uint32_t idx = 0U; idx < total; ++idx)
    {
        uint32_t offset = idx * YWA_TX_VIDEO_UDP_PAYLOAD_MAX;
        uint32_t chunk  = packet_len - offset;
        if (chunk > YWA_TX_VIDEO_UDP_PAYLOAD_MAX)
        {
            chunk = YWA_TX_VIDEO_UDP_PAYLOAD_MAX;
        }
        Ywa_PutBe16(datagram + 6, (uint16_t)idx);
        Ywa_PutBe16(datagram + 8, (uint16_t)total);

        if (idx == 0U)
        {
            /* 第 0 片：先写 4 字节大端总长度，再拷贝 JPEG 前段 */
            Ywa_PutBe32(datagram + YWA_TX_VIDEO_YV_HEADER_SIZE, packet_len);
            uint32_t copy = chunk - 4U;
            memcpy(datagram + YWA_TX_VIDEO_YV_HEADER_SIZE + 4U, jpeg, copy);
        }
        else
        {
            /* 后续片：从 JPEG 的 offset - 4 处续传 */
            memcpy(datagram + YWA_TX_VIDEO_YV_HEADER_SIZE,
                   jpeg + offset - 4U, chunk);
        }
        if (Ywa_RxLinkUdpSend(datagram, YWA_TX_VIDEO_YV_HEADER_SIZE + chunk) != 0)
        {
            return -1;
        }
    }
    return 0;
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 2.4 YAUD 音频包上传
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_TxAudio · YAUD 音频包上传");
            topic.navTitle = QStringLiteral("音频包上传");
            topic.summary = QStringLiteral("音频包 = 'YAUD' + 采样率 4B + 声道 1B + 采样格式 1B + PCM。TCP 外层再套 4 字节长度；UDP 直接作为一个数据报发出。");
            topic.codes.append({
                QStringLiteral("Ywa_TxAudio.c · YAUD 音频包封装与发送（一键复制）"),
                QStringLiteral("is_tcp=1 走 TCP 4 字节长度帧；is_tcp=0 直接作为 UDP 数据报发送。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_TxAudio.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（PC）：YAUD PCM 音频包上传例程
 * @details     音频包格式（共 10 字节头 + PCM）：
 *                'Y''A''U''D'(4B) + sampleRate(4B 大端) + channels(1B)
 *                + sampleFormat(1B) + PCM 数据
 *              sampleFormat 对应 Qt6 QAudioFormat::SampleFormat：
 *                UInt8 = 1，Int16 = 2（默认），Int32 = 3，Float32 = 4。
 *              TCP 链路外层再套 4 字节大端长度（与 Ywa_TxVideo.c 一致）；
 *              UDP 链路直接把整个 YAUD 包作为一个数据报发送。
 * @usage       1. 采集一帧 Int16 PCM 后调用 Ywa_TxAudioSendPcm()；
 *              2. TCP 传入已连接 fd 并置 is_tcp = 1；
 *              3. UDP 传入任意 fd 并置 is_tcp = 0（实际由 Ywa_RxLinkUdpSend 发送）。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/** @brief YAUD 魔数与帧头长度 */
#define YWA_TX_AUDIO_MAGIC0             'Y'
#define YWA_TX_AUDIO_MAGIC1             'A'
#define YWA_TX_AUDIO_MAGIC2             'U'
#define YWA_TX_AUDIO_MAGIC3             'D'
#define YWA_TX_AUDIO_HEADER_SIZE        10U
/** @brief 单个音频包最大 PCM 载荷（字节），可按缓冲调整 */
#define YWA_TX_AUDIO_PCM_MAX            1024U
/** @brief Qt6 QAudioFormat::Int16 的枚举值（16-bit 有符号 PCM） */
#define YWA_TX_AUDIO_FMT_INT16          2U

/** @brief TCP 写满底层函数（见 Ywa_TxVideo.c）；UDP 发送函数（见 Ywa_RxLinkNet.c） */
extern int Ywa_TxVideoWriteAll(int fd, const uint8_t *buf, uint32_t len);
extern int Ywa_RxLinkUdpSend(const void *data, uint32_t len);

/**
 * @brief  封装并发送一帧 YAUD 音频包
 * @param  pcm            Int16 PCM 采样数据首地址（交错多声道）
 * @param  frames         采样帧数（每个声道各占一个采样）
 * @param  sample_rate    采样率，例如 16000 / 44100 / 48000 Hz
 * @param  channels       声道数，1 = 单声道，2 = 立体声
 * @param  sample_format  QAudioFormat::SampleFormat 枚举值，Int16 用 2
 * @param  is_tcp         1 = TCP（外层加 4 字节长度）；0 = UDP 直接发数据报
 * @param  fd             TCP 已连接 socket（is_tcp = 1 时有效）
 * @return 0 = 成功；-1 = 参数非法或底层发送失败
 */
static int Ywa_TxAudioSendPcm(const int16_t *pcm, uint32_t frames,
                              uint32_t sample_rate, uint8_t channels,
                              uint8_t sample_format, int is_tcp, int fd)
{
    if (pcm == NULL || frames == 0U || channels == 0U ||
        sample_format != YWA_TX_AUDIO_FMT_INT16)
    {
        return -1;
    }
    uint32_t pcm_bytes = frames * (uint32_t)channels * 2U;  /* Int16 = 2 字节 */
    if (pcm_bytes > YWA_TX_AUDIO_PCM_MAX)
    {
        return -1;
    }

    uint8_t packet[YWA_TX_AUDIO_HEADER_SIZE + YWA_TX_AUDIO_PCM_MAX];
    packet[0] = YWA_TX_AUDIO_MAGIC0;
    packet[1] = YWA_TX_AUDIO_MAGIC1;
    packet[2] = YWA_TX_AUDIO_MAGIC2;
    packet[3] = YWA_TX_AUDIO_MAGIC3;
    Ywa_PutBe32(packet + 4, sample_rate);
    packet[8] = channels;
    packet[9] = sample_format;
    memcpy(packet + YWA_TX_AUDIO_HEADER_SIZE, pcm, pcm_bytes);

    uint32_t packet_len = YWA_TX_AUDIO_HEADER_SIZE + pcm_bytes;
    if (is_tcp)
    {
        uint8_t len_hdr[4];
        Ywa_PutBe32(len_hdr, packet_len);
        if (Ywa_TxVideoWriteAll(fd, len_hdr, sizeof(len_hdr)) != 0) return -1;
        return Ywa_TxVideoWriteAll(fd, packet, packet_len);
    }
    return Ywa_RxLinkUdpSend(packet, packet_len);
}
)YWA")
            });
            category.topics.append(topic);
        }

        // --------------------------------------------------------------------
        // 2.5 完整上传调度框架
        // --------------------------------------------------------------------
        {
            Ywa_ManualTopic topic;
            topic.title = QStringLiteral("Ywa_TxFull · 完整上传调度框架");
            topic.navTitle = QStringLiteral("上传调度框架");
            topic.summary = QStringLiteral("整合 FireWater 与 KeyValue 的周期上传调度框架，主循环按毫秒节拍调用 Ywa_TxFullTick() 即可。");
            topic.codes.append({
                QStringLiteral("Ywa_TxFull.c · 周期上传调度器（一键复制）"),
                QStringLiteral("在主循环里按毫秒节拍调用 Ywa_TxFullTick()，即可稳定推送多通道数据。"),
                QStringLiteral(R"YWA(/* =============================================================================
 * @file        Ywa_TxFull.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（PC / 手机）：完整上传调度框架
 * @details     将 FireWater 多通道与 KeyValue 键值对两种上行格式统一封装，
 *              支持周期调度发送。电脑端调试页默认 FireWater；切换格式时
 *              请先切上位机格式，再重连或清空接收缓存，避免混帧。
 * @usage       1. 实现 Ywa_TxFullWrite() 底层发送函数；
 *              2. 调用 Ywa_TxFullInit(&ctx, YWA_TX_FORMAT_FIREWATER, 20U)；
 *              3. 主循环中读取 millis() 并调用 Ywa_TxFullTick(&ctx, now_ms,
 *                 values, count)；
 *              4. 若需命名通道，可改用 YWA_TX_FORMAT_KEYVALUE 并传入通道名表。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

/** @brief 上位机调试页支持的数据格式枚举（须与电脑端所选格式一致） */
typedef enum Ywa_TxFormat
{
    YWA_TX_FORMAT_FIREWATER = 0,    /**< "<前缀>:v0,v1,..."（默认） */
    YWA_TX_FORMAT_KEYVALUE  = 1     /**< "ch0=v0,ch1=v1,..." */
} Ywa_TxFormat_t;

/** @brief 上传调度器上下文 */
typedef struct Ywa_TxContext
{
    Ywa_TxFormat_t  format;         /**< 当前上行格式 */
    uint32_t        period_ms;      /**< 发送周期（毫秒），0 表示禁用周期发送 */
    uint32_t        last_tick_ms;   /**< 上次发送时的毫秒计数 */
} Ywa_TxContext_t;

/** @brief 单帧文本缓冲上限（字节） */
#define YWA_TX_FULL_FRAME_MAX       256U
/** @brief 单帧最大通道数 */
#define YWA_TX_FULL_CH_MAX          32
/** @brief FireWater 默认前缀 */
#define YWA_TX_FULL_PREFIX          "Ywa"

/**
 * @brief  底层字节发送函数：按实际链路替换为 UART / TCP / UDP / SPP
 * @param  data 待发送缓冲区
 * @param  len  待发送字节数
 * @return 实际成功发送字节数；失败返回 0 或负值
 */
static int Ywa_TxFullWrite(const void *data, uint32_t len)
{
    extern int Ywa_RxLinkSerialWrite(const void *data, uint32_t len);
    return Ywa_RxLinkSerialWrite(data, len);
}

/**
 * @brief  初始化上传调度器
 * @param  ctx       上下文指针
 * @param  format    上传格式（见 Ywa_TxFormat_t）
 * @param  period_ms 上传周期（毫秒），建议 10~50；0 表示不自动发送
 */
static void Ywa_TxFullInit(Ywa_TxContext_t *ctx,
                           Ywa_TxFormat_t format, uint32_t period_ms)
{
    ctx->format       = format;
    ctx->period_ms    = period_ms;
    ctx->last_tick_ms = 0U;
}

/**
 * @brief  运行期切换上传格式
 * @param  ctx    上下文指针
 * @param  format 新格式
 * @note   切换后请同步切电脑端调试页「数据格式」并清空接收缓存
 */
static void Ywa_TxFullSetFormat(Ywa_TxContext_t *ctx, Ywa_TxFormat_t format)
{
    ctx->format = format;
}

/**
 * @brief  立即组装并发送一帧数据（不受周期限制）
 * @param  ctx    上下文指针
 * @param  values 通道数值数组，下标 0..count-1 对应 ch0..ch(count-1)
 * @param  count  通道数量（1 ~ YWA_TX_FULL_CH_MAX）
 * @return 实际发送字节数；参数非法或缓冲不足返回 0
 */
static int Ywa_TxFullSendFrame(const Ywa_TxContext_t *ctx,
                               const double *values, int count)
{
    if (ctx == NULL || values == NULL || count <= 0 || count > YWA_TX_FULL_CH_MAX)
    {
        return 0;
    }
    char line[YWA_TX_FULL_FRAME_MAX];
    int pos = 0;

    if (ctx->format == YWA_TX_FORMAT_FIREWATER)
    {
        pos = snprintf(line, sizeof(line), "%s:", YWA_TX_FULL_PREFIX);
        if (pos < 0 || (size_t)pos >= sizeof(line)) return 0;
        for (int i = 0; i < count; ++i)
        {
            int w = snprintf(line + pos, sizeof(line) - (size_t)pos - 2U,
                             "%s%.3f", (i == 0) ? " " : ", ", values[i]);
            if (w <= 0 || (size_t)pos + (size_t)w + 2U >= sizeof(line)) return 0;
            pos += w;
        }
    }
    else
    {
        for (int i = 0; i < count; ++i)
        {
            int w = snprintf(line + pos, sizeof(line) - (size_t)pos - 2U,
                             "%sch%d=%.3f", (i == 0) ? "" : ",", i, values[i]);
            if (w <= 0 || (size_t)pos + (size_t)w + 2U >= sizeof(line)) return 0;
            pos += w;
        }
    }
    line[pos++] = '\n';
    line[pos]   = '\0';
    return Ywa_TxFullWrite(line, (uint32_t)pos);
}

/**
 * @brief  周期调度入口：在主循环中调用，到达周期时发出一帧
 * @param  ctx        上下文指针
 * @param  now_ms     当前毫秒计数（HAL_GetTick / millis）
 * @param  values     通道数值数组
 * @param  count      通道数量
 * @return 本函数实际发送的字节数；未到周期返回 0
 */
static int Ywa_TxFullTick(Ywa_TxContext_t *ctx, uint32_t now_ms,
                          const double *values, int count)
{
    if (ctx == NULL || ctx->period_ms == 0U) return 0;
    if ((uint32_t)(now_ms - ctx->last_tick_ms) < ctx->period_ms) return 0;
    ctx->last_tick_ms = now_ms;
    return Ywa_TxFullSendFrame(ctx, values, count);
}
)YWA")
            });
            category.topics.append(topic);
        }

        result.append(category);
    }

    return result;
}
} // namespace Ywa_ManualContent
