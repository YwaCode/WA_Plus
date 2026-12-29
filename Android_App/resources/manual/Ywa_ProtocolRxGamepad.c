/* =============================================================================
 * @file        Ywa_ProtocolRxGamepad.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 上位机（手机端）→ 下位机：手柄摇杆 + 技能组合帧解析例程
 *
 * @details     适用链路：TCP 客户端 / TCP 服务端 / UDP / 蓝牙 SPP / 串口透传。
 *
 *              【手机端手柄编辑抽屉：轮盘指令模板设为 J:%3,%4,%5，勾选「追加换行」】
 *                %1  角度 0~359       （0° = 正右，逆时针增大）
 *                %2  力度 0~100       （中心 8% 死区内为 0）
 *                %3  横向 X -100~100  （向右为正）
 *                %4  纵向 Y -100~100  （向上为正）
 *                %5  按住技能序号串   （0 = 无，1 = 技能1，1+2 = 技能1与技能2同按）
 *
 *              实帧示例：
 *                J:70,70,1+2\r\n  → X=70  Y=70  技能1、2同时按住
 *                J:0,0,0\r\n      → 摇杆回中、全部技能松开
 *
 *              若习惯角度+力度，模板可改为 J:%1,%2,%5，解析函数无需修改。
 *              技能按钮自身还会独立发送 command / releaseCommand（默认 1 / 0），
 *              建议把技能模板改成 K:1 / K:0 以区分不同技能；本例程以 %5 组合帧
 *              为准推导技能边沿，天然支持多指并发，不会与独立指令冲突。
 *
 * @usage       1. 每收到 1 字节调用 Ywa_RxGamepadPushByte(byte)；
 *              2. 实现 Ywa_RxGamepadOnStick / Ywa_RxGamepadOnSkill 两个业务回调；
 *              3. 断线重连时调用 Ywa_RxGamepadReset() 清空上一帧技能状态。
 * ============================================================================= */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/** @brief 手柄单行帧缓冲上限（字节） */
#define YWA_RX_GAMEPAD_LINE_MAX    96
/** @brief 技能位掩码支持的最大技能编号（1~31 对应 bit0~bit30） */
#define YWA_RX_GAMEPAD_SKILL_MAX   31

/** @brief 行缓冲、当前写入长度、上一帧技能位掩码（用于边沿检测） */
static char     Ywa_RxGamepadLine[YWA_RX_GAMEPAD_LINE_MAX];
static uint32_t Ywa_RxGamepadLen = 0U;
static uint32_t Ywa_RxGamepadLastSkillMask = 0U;

/* -----------------------------------------------------------------------------
 * 业务回调：由下位机工程自行实现
 * --------------------------------------------------------------------------- */
/**
 * @brief  摇杆实时数值回调（每次收到 J: 帧都会触发）
 * @param  x            横向分量 -100~100（向右为正）
 * @param  y            纵向分量 -100~100（向上为正）
 * @param  skills_mask  当前同时按住的技能位掩码（bit0 = 技能1，bit1 = 技能2 ...）
 */
extern void Ywa_RxGamepadOnStick(int x, int y, uint32_t skills_mask);

/**
 * @brief  技能按下 / 松开边沿回调（由相邻两帧 %5 自动差分得出）
 * @param  slot     技能序号 1~31
 * @param  pressed  1 = 本帧刚按下，0 = 本帧刚松开
 */
extern void Ywa_RxGamepadOnSkill(int slot, int pressed);

/* -----------------------------------------------------------------------------
 * 内部解析函数
 * --------------------------------------------------------------------------- */
/**
 * @brief  把 "1+2+3" 形式的技能串转换成位掩码
 * @param  text      技能序号串，"0" 或 NULL 表示无技能按住
 * @return 位掩码：技能 N 对应 (1U << (N - 1))
 */
static uint32_t Ywa_RxGamepadParseSkillMask(const char *text)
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
            if (slot <= YWA_RX_GAMEPAD_SKILL_MAX)
            {
                mask |= (1U << (slot - 1));
            }
        }
        /* 忽略 '+' 与 '0'（"0" 表示无技能按下） */
        ++p;
    }
    return mask;
}

/**
 * @brief  根据新旧技能掩码推导出按下 / 松开边沿，并更新缓存
 * @param  new_mask  本帧解析出的技能位掩码
 */
static void Ywa_RxGamepadApplySkillMask(uint32_t new_mask)
{
    int i;

    for (i = 0; i < YWA_RX_GAMEPAD_SKILL_MAX; ++i)
    {
        uint32_t bit = (1U << i);
        int now  = ((new_mask & bit) != 0U) ? 1 : 0;
        int last = ((Ywa_RxGamepadLastSkillMask & bit) != 0U) ? 1 : 0;

        if ((now == 1) && (last == 0))
        {
            Ywa_RxGamepadOnSkill(i + 1, 1);
        }
        else if ((now == 0) && (last == 1))
        {
            Ywa_RxGamepadOnSkill(i + 1, 0);
        }
    }

    Ywa_RxGamepadLastSkillMask = new_mask;
}

/**
 * @brief  解析单行 J: 组合帧
 * @param  line     以 '\0' 结尾的文本行
 * @return 1 = 已处理；0 = 非 J: 帧或格式不合法
 */
static int Ywa_RxGamepadParseLine(const char *line)
{
    const char *p = NULL;
    char *end1 = NULL;
    char *end2 = NULL;
    long x = 0;
    long y = 0;
    uint32_t mask = 0U;

    if ((line == NULL) || (line[0] != 'J') || (line[1] != ':'))
    {
        return 0;
    }

    /* 第 1 个数值：X（或模板为 %1 时的角度） */
    p = line + 2;
    x = strtol(p, &end1, 10);
    if ((end1 == p) || (*end1 != ','))
    {
        return 0;
    }

    /* 第 2 个数值：Y（或模板为 %2 时的力度） */
    y = strtol(end1 + 1, &end2, 10);
    if ((end2 == (end1 + 1)) || (*end2 != ','))
    {
        return 0;
    }

    /* 第 3 段：技能序号串，如 0 / 1 / 1+2 */
    mask = Ywa_RxGamepadParseSkillMask(end2 + 1);

    /* 先发技能边沿，再发摇杆数值，保证收到摇杆帧时技能状态已同步 */
    Ywa_RxGamepadApplySkillMask(mask);
    Ywa_RxGamepadOnStick((int)x, (int)y, mask);
    return 1;
}

/* -----------------------------------------------------------------------------
 * 对外接口
 * --------------------------------------------------------------------------- */
/**
 * @brief  字节流驱动入口：在接收循环中对每个字节调用一次
 * @param  byte   接收到的原始字节
 * @return 1 = 凑齐一帧并已分发；0 = 未凑齐或非手柄帧
 */
int Ywa_RxGamepadPushByte(uint8_t byte)
{
    int done = 0;

    if (byte == (uint8_t)'\r')
    {
        return 0;
    }

    if (byte == (uint8_t)'\n')
    {
        Ywa_RxGamepadLine[Ywa_RxGamepadLen] = '\0';
        done = Ywa_RxGamepadParseLine(Ywa_RxGamepadLine);
        Ywa_RxGamepadLen = 0U;
        return done;
    }

    if (Ywa_RxGamepadLen < (YWA_RX_GAMEPAD_LINE_MAX - 1U))
    {
        Ywa_RxGamepadLine[Ywa_RxGamepadLen++] = (char)byte;
    }
    else
    {
        Ywa_RxGamepadLen = 0U;
    }
    return 0;
}

/**
 * @brief  重置解析状态（断线 / 返回主菜单时调用，避免技能卡在"按住"状态）
 */
void Ywa_RxGamepadReset(void)
{
    Ywa_RxGamepadLen = 0U;
    Ywa_RxGamepadLine[0] = '\0';
    Ywa_RxGamepadLastSkillMask = 0U;
}

/**
 * @brief  获取当前技能位掩码（业务层可随时查询）
 * @return 位掩码，技能 N 对应 (1U << (N - 1))
 */
uint32_t Ywa_RxGamepadGetSkillMask(void)
{
    return Ywa_RxGamepadLastSkillMask;
}
