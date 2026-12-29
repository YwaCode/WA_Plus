/* =============================================================================
 * @file        Ywa_ProtocolRxFull.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 上位机（手机端）→ 下位机：完整接收框架（行缓冲 + 统一分发）
 *
 * @details     一份文件覆盖调试页与手柄控制台下发的全部指令，可直接粘贴到
 *              STM32 / ESP32 / Arduino / Linux 串口或网络接收循环中。
 *
 *              【手机端推荐模板汇总（均勾选「追加换行」）】
 *                调试按键：按下 K:<id>:1，松开 K:<id>:0  （默认 1 / 0）
 *                调试滑条：S:%1                           （默认 %1）
 *                手柄轮盘：J:%3,%4,%5                     （默认 %1,%2）
 *                手柄技能：K:<slot>:1 / K:<slot>:0        （默认 1 / 0）
 *
 *              帧示例：
 *                K:1\r\n              → 1 号按键按下
 *                K:0\r\n              → 1 号按键松开
 *                S:64\r\n             → 滑动条实时值 64
 *                J:70,70,1+2\r\n      → 摇杆 X=70 Y=70，技能1与技能2同时按住
 *                J:0,0,0\r\n          → 摇杆回中，全部技能松开
 *
 * @usage       1. 实现文件底部声明的 4 个 Ywa_RxFullOn* 业务回调；
 *              2. 每收到 1 字节调用 Ywa_RxFullPushByte(byte)；
 *              3. 未勾选「追加换行」时，在链路空闲超时调用 Ywa_RxFullFlush()；
 *              4. 断线重连 / 退出手柄页时调用 Ywa_RxFullReset() 释放技能状态。
 * ============================================================================= */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** @brief 单行文本帧最大长度（字节），超出即丢弃并重新同步 */
#define YWA_RX_FULL_LINE_MAX    128
/** @brief 组合帧支持的最大技能编号 */
#define YWA_RX_FULL_SKILL_MAX   31

static char     Ywa_RxFullLine[YWA_RX_FULL_LINE_MAX];
static uint32_t Ywa_RxFullLen = 0U;
static uint32_t Ywa_RxFullSkillMask = 0U;

/* -----------------------------------------------------------------------------
 * 业务回调：由下位机工程自行实现
 * --------------------------------------------------------------------------- */
/** @brief 按键状态变化：@p pressed 为 1 按下、0 松开 */
extern void Ywa_RxFullOnKey(int key_id, int pressed);
/** @brief 滑动条数值更新 */
extern void Ywa_RxFullOnSlider(int value);
/** @brief 手柄摇杆实时位置：@p x / @p y 范围 -100~100，@p skills_mask 为同按技能掩码 */
extern void Ywa_RxFullOnJoystick(int x, int y, uint32_t skills_mask);
/** @brief 组合帧推导出的技能边沿：@p pressed 为 1 刚按下、0 刚松开 */
extern void Ywa_RxFullOnSkill(int slot, int pressed);

/* -----------------------------------------------------------------------------
 * 内部工具函数
 * --------------------------------------------------------------------------- */
/**
 * @brief  解析 "1+2+3" 技能串为位掩码
 * @param  text 技能序号串，"0" 或 NULL 表示无
 * @return 技能 N 对应 bit(N-1)
 */
static uint32_t Ywa_RxFullParseSkills(const char *text)
{
    uint32_t mask = 0U;
    const char *p = text;

    if (p == NULL)
    {
        return 0U;
    }
    while (*p != '\0')
    {
        if ((*p >= '1') && (*p <= '9'))
        {
            int slot = (*p - '0');
            if (slot <= YWA_RX_FULL_SKILL_MAX)
            {
                mask |= (1U << (slot - 1));
            }
        }
        ++p;
    }
    return mask;
}

/**
 * @brief  对比上一帧技能掩码，触发按下 / 松开边沿回调
 * @param  mask 本帧技能位掩码
 */
static void Ywa_RxFullApplySkills(uint32_t mask)
{
    int i;

    for (i = 0; i < YWA_RX_FULL_SKILL_MAX; ++i)
    {
        uint32_t bit  = (1U << i);
        int now  = ((mask & bit) != 0U) ? 1 : 0;
        int last = ((Ywa_RxFullSkillMask & bit) != 0U) ? 1 : 0;

        if ((now == 1) && (last == 0))
        {
            Ywa_RxFullOnSkill(i + 1, 1);
        }
        else if ((now == 0) && (last == 1))
        {
            Ywa_RxFullOnSkill(i + 1, 0);
        }
    }
    Ywa_RxFullSkillMask = mask;
}

/* -----------------------------------------------------------------------------
 * 统一帧分发
 * --------------------------------------------------------------------------- */
/**
 * @brief  分发一行完整指令（已去掉 \r \n）
 * @param  line 以 '\0' 结尾的文本行
 * @return 1 = 已识别；0 = 空行或未匹配（静默忽略，避免打断日志）
 */
static int Ywa_RxFullDispatch(const char *line)
{
    char *end = NULL;

    if ((line == NULL) || (line[0] == '\0'))
    {
        return 0;
    }

    /* 1) 手柄组合帧 J:x,y,1+2（模板 J:%3,%4,%5 或 J:%1,%2,%5） */
    if ((line[0] == 'J') && (line[1] == ':'))
    {
        const char *p = line + 2;
        char *end1 = NULL;
        char *end2 = NULL;
        long a = strtol(p, &end1, 10);
        long b = 0;
        uint32_t mask = 0U;

        if ((end1 == p) || (*end1 != ','))
        {
            return 0;
        }
        b = strtol(end1 + 1, &end2, 10);
        if ((end2 == (end1 + 1)) || (*end2 != ','))
        {
            return 0;
        }
        mask = Ywa_RxFullParseSkills(end2 + 1);
        Ywa_RxFullApplySkills(mask);
        Ywa_RxFullOnJoystick((int)a, (int)b, mask);
        return 1;
    }

    /* 2) 按键帧 K:<id>:<0|1> / K:<id>,<0|1>（调试按键与手柄技能通用） */
    if ((line[0] == 'K') && ((line[1] == ':') || (line[1] == '_')))
    {
        int id = 0;
        int state = 0;
        char sep = '\0';
        if ((sscanf(line + 2, "%d%c%d", &id, &sep, &state) == 3) &&
            ((sep == ':') || (sep == ',')))
        {
            Ywa_RxFullOnKey(id, (state != 0) ? 1 : 0);
            return 1;
        }
    }

    /* 3) 滑条帧 S:<数值> / V:<数值>（模板 S:%1） */
    if (((line[0] == 'S') || (line[0] == 'V')) && (line[1] == ':'))
    {
        long v = strtol(line + 2, &end, 10);
        if (end != (line + 2))
        {
            Ywa_RxFullOnSlider((int)v);
            return 1;
        }
    }

    /* 4) 默认纯文本："1"/"0" 为按键，其余纯数字为滑条实时值 */
    {
        long v = strtol(line, &end, 10);
        if ((end != line) && (*end == '\0'))
        {
            if ((v == 0) || (v == 1))
            {
                Ywa_RxFullOnKey(1, (int)v);
            }
            else
            {
                Ywa_RxFullOnSlider((int)v);
            }
            return 1;
        }
    }

    return 0;
}

/* -----------------------------------------------------------------------------
 * 对外接口
 * --------------------------------------------------------------------------- */
/**
 * @brief  字节流驱动入口：串口 / TCP / UDP / SPP 每收到 1 字节调用一次
 * @param  byte 接收到的原始字节
 * @return 1 = 凑齐一帧并已分发；0 = 未凑齐或无效帧
 */
int Ywa_RxFullPushByte(uint8_t byte)
{
    if (byte == (uint8_t)'\r')
    {
        return 0;
    }

    if (byte == (uint8_t)'\n')
    {
        int has_frame = (Ywa_RxFullLen > 0U) ? 1 : 0;
        Ywa_RxFullLine[Ywa_RxFullLen] = '\0';
        Ywa_RxFullLen = 0U;
        if (has_frame)
        {
            (void)Ywa_RxFullDispatch(Ywa_RxFullLine);
        }
        return has_frame;
    }

    if (Ywa_RxFullLen < (YWA_RX_FULL_LINE_MAX - 1U))
    {
        Ywa_RxFullLine[Ywa_RxFullLen++] = (char)byte;
    }
    else
    {
        Ywa_RxFullLen = 0U;
    }
    return 0;
}

/**
 * @brief  空闲超时切帧（手机端未勾选「追加换行」时调用）
 * @return 1 = 分发了残留帧；0 = 无残留
 */
int Ywa_RxFullFlush(void)
{
    if (Ywa_RxFullLen == 0U)
    {
        return 0;
    }
    Ywa_RxFullLine[Ywa_RxFullLen] = '\0';
    Ywa_RxFullLen = 0U;
    return Ywa_RxFullDispatch(Ywa_RxFullLine);
}

/**
 * @brief  复位解析缓冲与技能状态（断线 / 返回菜单时调用）
 */
void Ywa_RxFullReset(void)
{
    Ywa_RxFullLen = 0U;
    Ywa_RxFullLine[0] = '\0';
    Ywa_RxFullSkillMask = 0U;
}

/* =============================================================================
 * 主循环集成示例：
 *
 *   while (1)
 *   {
 *       while (Ywa_UartReadByte(&b))
 *       {
 *           (void)Ywa_RxFullPushByte(b);
 *       }
 *       if (Ywa_ElapsedMs(&last_rx_ms) > 15U)
 *       {
 *           (void)Ywa_RxFullFlush();   // 仅在手机端未追加换行时才需要
 *       }
 *   }
 * ============================================================================= */
