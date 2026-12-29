/* =============================================================================
 * @file        Ywa_ProtocolRxControls.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 上位机（手机端）→ 下位机：调试按键 / 滑动条指令解析例程
 *
 * @details     适用链路：TCP 客户端 / TCP 服务端 / UDP / 蓝牙 SPP / 串口透传。
 *              手机端下发的均为 UTF-8 纯文本行帧，勾选「追加换行」后以 \r\n 结束。
 *
 *              【手机端推荐控件模板】
 *                调试按键：按下 K:1，松开 K:0（%1 可换成任意按键编号）
 *                调试滑条：S:%1（%1 被替换为滑动条实时数值）
 *                实际线帧：K:1\r\n  K:0\r\n  S:64\r\n
 *
 *              【兼容默认模板】
 *                若保持默认「1 / 0」与「%1」，则纯文本 "1"/"0" 按按键解析，
 *                其余纯数字按滑动条数值解析（见 Ywa_RxControlsParseLine 分支三）。
 *
 * @usage       1. 每收到 1 个字节调用 Ywa_RxControlsPushByte(byte)；
 *              2. 实现 Ywa_RxControlsOnKey / Ywa_RxControlsOnSlider 两个弱回调
 *                 （或将其声明为 extern，由业务文件提供同名实现）；
 *              3. 若手机端未勾选「追加换行」，在链路空闲 10~20ms 时调用
 *                 Ywa_RxControlsFlush() 立即切帧。
 * ============================================================================= */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** @brief 单行指令缓冲区最大长度（字节），超出则丢弃并重新同步帧头 */
#define YWA_RX_CONTROLS_LINE_MAX   128

/** @brief 内部行缓冲与当前写入长度 */
static char     Ywa_RxControlsLine[YWA_RX_CONTROLS_LINE_MAX];
static uint32_t Ywa_RxControlsLen = 0U;

/* -----------------------------------------------------------------------------
 * 业务回调：由下位机工程自行实现（放在 main.c / app.c 中）
 * --------------------------------------------------------------------------- */
/**
 * @brief  按键状态变化回调
 * @param  key_id   按键编号，与手机端 K:<id>:<0|1> 中的 <id> 一致
 * @param  pressed  1 = 按下，0 = 松开
 */
extern void Ywa_RxControlsOnKey(int key_id, int pressed);

/**
 * @brief  滑动条数值更新回调
 * @param  value    手机端模板 S:%1 替换后的实时数值（范围由控件配置决定）
 */
extern void Ywa_RxControlsOnSlider(int value);

/* -----------------------------------------------------------------------------
 * 内部解析函数
 * --------------------------------------------------------------------------- */
/**
 * @brief  解析单行文本指令（已剔除 \r 与 \n）
 * @param  line     以 '\0' 结尾的 UTF-8 文本行
 * @return 1 = 已识别并分发；0 = 未识别（忽略）
 */
static int Ywa_RxControlsParseLine(const char *line)
{
    char *end = NULL;

    if ((line == NULL) || (line[0] == '\0'))
    {
        return 0;
    }

    /* 分支一：K:<id>:<0|1> 或 K:<id>,<0|1>（推荐按键模板 K:1 / K:0） */
    if ((line[0] == 'K') && ((line[1] == ':') || (line[1] == '_')))
    {
        int  id    = 0;
        int  state = 0;
        char sep   = '\0';

        if ((sscanf(line + 2, "%d%c%d", &id, &sep, &state) == 3) &&
            ((sep == ':') || (sep == ',')))
        {
            Ywa_RxControlsOnKey(id, (state != 0) ? 1 : 0);
            return 1;
        }
    }

    /* 分支二：S:<数值> / V:<数值>（推荐滑条模板 S:%1，支持负数与小数截断） */
    if (((line[0] == 'S') || (line[0] == 'V')) && (line[1] == ':'))
    {
        long v = strtol(line + 2, &end, 10);
        if (end != (line + 2))
        {
            Ywa_RxControlsOnSlider((int)v);
            return 1;
        }
    }

    /* 分支三：默认纯文本模板 —— "1"/"0" 为 1 号按键，其余纯数字为滑条值 */
    long v = strtol(line, &end, 10);
    if ((end != line) && (*end == '\0'))
    {
        if ((v == 0) || (v == 1))
        {
            Ywa_RxControlsOnKey(1, (int)v);
        }
        else
        {
            Ywa_RxControlsOnSlider((int)v);
        }
        return 1;
    }

    return 0;
}

/* -----------------------------------------------------------------------------
 * 对外接口
 * --------------------------------------------------------------------------- */
/**
 * @brief  字节流驱动入口：在串口中断 / 网络接收循环中每收到 1 字节调用一次
 * @param  byte     接收到的原始字节
 * @return 1 = 本字节凑齐了一帧并已分发；0 = 尚未凑齐或为无效帧
 */
int Ywa_RxControlsPushByte(uint8_t byte)
{
    if (byte == (uint8_t)'\r')
    {
        /* 忽略 CR，统一以 LF 作为帧结束符，兼容 \r\n 与 \n 两种换行 */
        return 0;
    }

    if (byte == (uint8_t)'\n')
    {
        int has_frame = (Ywa_RxControlsLen > 0U) ? 1 : 0;
        Ywa_RxControlsLine[Ywa_RxControlsLen] = '\0';
        Ywa_RxControlsLen = 0U;

        if (has_frame)
        {
            (void)Ywa_RxControlsParseLine(Ywa_RxControlsLine);
        }
        return has_frame;
    }

    if (Ywa_RxControlsLen < (YWA_RX_CONTROLS_LINE_MAX - 1U))
    {
        Ywa_RxControlsLine[Ywa_RxControlsLen++] = (char)byte;
    }
    else
    {
        /* 超长异常帧：清空缓冲重新同步下一个帧头，避免后续指令持续错位 */
        Ywa_RxControlsLen = 0U;
    }

    return 0;
}

/**
 * @brief  链路空闲超时切帧：手机端未勾选「追加换行」时，在空闲 10~20ms 后调用
 * @return 1 = 分发了缓冲中的残留帧；0 = 缓冲为空
 */
int Ywa_RxControlsFlush(void)
{
    if (Ywa_RxControlsLen == 0U)
    {
        return 0;
    }

    Ywa_RxControlsLine[Ywa_RxControlsLen] = '\0';
    Ywa_RxControlsLen = 0U;
    return Ywa_RxControlsParseLine(Ywa_RxControlsLine);
}

/**
 * @brief  清空接收缓冲（断线重连 / 切换协议时调用）
 */
void Ywa_RxControlsReset(void)
{
    Ywa_RxControlsLen = 0U;
    Ywa_RxControlsLine[0] = '\0';
}

/* =============================================================================
 * 串口接收中断示例（STM32 HAL / ESP-IDF / Arduino 均可套用）：
 *
 *   while (Ywa_UartReadByte(&b))
 *   {
 *       (void)Ywa_RxControlsPushByte(b);
 *   }
 * ============================================================================= */
