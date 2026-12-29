/* =============================================================================
 * @file        Ywa_ProtocolTxFull.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（手机端 / PC）：完整上传调度框架
 *
 * @details     整合 FireWater 多通道与 KeyValue 键值对两种上位机格式，
 *              提供格式切换、周期节流、帧/错误计数，可直接贴进 STM32 / ESP32 /
 *              Arduino 主循环，实现传感器数据的实时波形上传。
 *
 *              【必须与手机端调试页「数据格式」保持一致】
 *                YWA_TX_FORMAT_FIREWATER → 手机端选择「FireWater 多通道」
 *                    发出：Ywa:12.345,-8.200,100.000\r\n（通道自动 ch0/ch1/ch2）
 *                YWA_TX_FORMAT_KEYVALUE  → 手机端选择「KeyValue 键值对」
 *                    发出：ch0=12.345,ch1=-8.200,ch2=100.000\r\n（通道按名匹配）
 *
 *              两种格式均以 '\n' 切帧，建议 '\r\n' 结束；数据区只能含数值，
 *              不能出现 NaN、Inf、单位或中文，否则上位机会整帧忽略。
 *
 *              【与接收侧的配合】
 *              本文件只负责「下位机上传」，与 Ywa_ProtocolRxFull.c（下位机解析
 *              手机端指令）互不冲突，两者可同时加入工程，共用同一条链路的
 *              Ywa_TxFullWrite() 与字节接收循环，即可组成完整双向调试系统。
 *
 * @usage       1. 实现 Ywa_TxFullWrite() 底层字节发送函数；
 *              2. 主循环开头调用 Ywa_TxFullInit(&ctx, 格式, 周期)；
 *              3. 每次采样后调用 Ywa_TxFullTask(&ctx, Ywa_GetMillis(), values, n)。
 * ============================================================================= */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/** @brief 单帧缓冲上限（字节） */
#define YWA_TX_FULL_FRAME_MAX     256
/** @brief 最大上传通道数 */
#define YWA_TX_FULL_CH_MAX        32
/** @brief KeyValue 模式下默认通道名最大长度 */
#define YWA_TX_FULL_NAME_MAX      16
/** @brief FireWater 模式默认帧前缀 */
#define YWA_TX_FULL_PREFIX        "Ywa"

/**
 * @brief 上位机数据格式枚举（必须与手机端调试页所选格式一致）
 */
typedef enum Ywa_TxFormat
{
    YWA_TX_FORMAT_FIREWATER = 0,  /**< "<prefix>:v0,v1,...\r\n"，自动命名 ch0/ch1/... */
    YWA_TX_FORMAT_KEYVALUE  = 1   /**< "ch0=v0,ch1=v1,...\r\n"，按通道名匹配 */
} Ywa_TxFormat_t;

/**
 * @brief 上传控制器上下文（业务层保存一个实例即可）
 */
typedef struct Ywa_TxContext
{
    Ywa_TxFormat_t format;      /**< 当前使用的上传格式 */
    uint32_t       period_ms;   /**< 上传周期（毫秒），建议 20~100 */
    uint32_t       last_tx_ms;  /**< 上一次成功触发上传的毫秒时间戳 */
    uint32_t       frame_count; /**< 累计上传成功帧数（用于运行状态指示） */
    uint32_t       error_count; /**< 累计失败帧数（参数非法或底层写失败） */
} Ywa_TxContext_t;

/**
 * @brief  底层字节发送函数：在此接入 UART / TCP / UDP / 蓝牙 SPP 的发送接口
 * @param  data 待发送缓冲区
 * @param  len  待发送字节数
 * @return 实际写入字节数，失败返回 0 或负值
 *
 * @note   示例（STM32 HAL）：
 *           return (HAL_UART_Transmit(&huart2, (uint8_t*)data, len, 10) == HAL_OK)
 *                  ? (int)len : 0;
 */
extern int Ywa_TxFullWrite(const uint8_t *data, uint32_t len);

/**
 * @brief  校验有限数值（避免上位机把 nan / inf 当成非法帧丢弃）
 */
static int Ywa_TxFullIsFinite(double v)
{
    return ((v == v) && (v <= 1e30) && (v >= -1e30)) ? 1 : 0;
}

/**
 * @brief  初始化上传控制器
 * @param  ctx        上下文指针
 * @param  format     上传格式（见 Ywa_TxFormat_t）
 * @param  period_ms  上传周期（毫秒），为 0 时禁用自动周期发送
 */
void Ywa_TxFullInit(Ywa_TxContext_t *ctx, Ywa_TxFormat_t format, uint32_t period_ms)
{
    if (ctx == NULL)
    {
        return;
    }
    ctx->format      = format;
    ctx->period_ms   = period_ms;
    ctx->last_tx_ms  = 0U;
    ctx->frame_count = 0U;
    ctx->error_count = 0U;
}

/**
 * @brief  运行期切换上传格式
 * @param  ctx    上下文指针
 * @param  format 新格式
 * @note   切换格式时请先切手机端「数据格式」并重新连接/清空接收缓存，
 *         避免旧格式残留帧影响新格式解析。
 */
void Ywa_TxFullSetFormat(Ywa_TxContext_t *ctx, Ywa_TxFormat_t format)
{
    if (ctx == NULL)
    {
        return;
    }
    ctx->format = format;
}

/**
 * @brief  立即组装并发送一帧数据（不检查周期）
 * @param  ctx    上传控制器上下文
 * @param  values 通道数值数组，下标即通道序号（values[0] → ch0）
 * @param  count  通道数量，范围 1 ~ YWA_TX_FULL_CH_MAX
 * @return 实际发送字节数；失败返回 0 并累加 error_count
 */
int Ywa_TxFullSendNow(Ywa_TxContext_t *ctx, const double *values, int count)
{
    char frame[YWA_TX_FULL_FRAME_MAX];
    int  used = 0;
    int  i = 0;
    int  written = 0;

    if ((ctx == NULL) || (values == NULL) || (count <= 0) ||
        (count > YWA_TX_FULL_CH_MAX))
    {
        return 0;
    }

    /* 校验全部数值，任一非法即整帧放弃，避免发出半截数据 */
    for (i = 0; i < count; ++i)
    {
        if (!Ywa_TxFullIsFinite(values[i]))
        {
            ctx->error_count++;
            return 0;
        }
    }

    /* 按当前格式生成帧头与数据区 */
    if (ctx->format == YWA_TX_FORMAT_KEYVALUE)
    {
        for (i = 0; i < count; ++i)
        {
            int n = snprintf(frame + used, sizeof(frame) - (size_t)used,
                             "%sch%d=%.3f",
                             (i == 0) ? "" : ",", i, values[i]);
            if ((n < 0) || ((size_t)(used + n) >= sizeof(frame) - 2U))
            {
                ctx->error_count++;
                return 0;
            }
            used += n;
        }
    }
    else
    {
        used = snprintf(frame, sizeof(frame), "%s:", YWA_TX_FULL_PREFIX);
        if ((used < 0) || ((size_t)used >= sizeof(frame) - 2U))
        {
            ctx->error_count++;
            return 0;
        }
        for (i = 0; i < count; ++i)
        {
            int n = snprintf(frame + used, sizeof(frame) - (size_t)used,
                             "%s%.3f",
                             (i == 0) ? "" : ",", values[i]);
            if ((n < 0) || ((size_t)(used + n) >= sizeof(frame) - 2U))
            {
                ctx->error_count++;
                return 0;
            }
            used += n;
        }
    }

    /* 统一以 \r\n 结尾：上位机按 '\n' 切帧并自动剔除 '\r' */
    frame[used++] = '\r';
    frame[used++] = '\n';

    written = Ywa_TxFullWrite((const uint8_t *)frame, (uint32_t)used);
    if (written > 0)
    {
        ctx->frame_count++;
    }
    else
    {
        ctx->error_count++;
    }
    return written;
}

/**
 * @brief  周期调度入口：到时间才发一帧，适合放到 while(1) 主循环
 * @param  ctx     上传控制器上下文
 * @param  now_ms  当前系统毫秒计数（单调递增）
 * @param  values  通道数值数组
 * @param  count   通道数量
 * @return 实际发送字节数；未到周期或失败返回 0
 */
int Ywa_TxFullTask(Ywa_TxContext_t *ctx, uint32_t now_ms,
                   const double *values, int count)
{
    if ((ctx == NULL) || (ctx->period_ms == 0U))
    {
        return 0;
    }
    if ((uint32_t)(now_ms - ctx->last_tx_ms) < ctx->period_ms)
    {
        return 0;   /* 未到发送周期 */
    }

    ctx->last_tx_ms = now_ms;
    return Ywa_TxFullSendNow(ctx, values, count);
}

/** @brief 获取累计成功上传帧数（可做 LED 心跳或运行统计） */
uint32_t Ywa_TxFullGetFrameCount(const Ywa_TxContext_t *ctx)
{
    return (ctx != NULL) ? ctx->frame_count : 0U;
}

/** @brief 获取累计失败帧数（便于排查格式非法或链路断开） */
uint32_t Ywa_TxFullGetErrorCount(const Ywa_TxContext_t *ctx)
{
    return (ctx != NULL) ? ctx->error_count : 0U;
}

/* =============================================================================
 * 主循环集成示例（与接收框架 Ywa_ProtocolRxFull.c 并存）：
 *
 *   static Ywa_TxContext_t s_tx;
 *
 *   int main(void)
 *   {
 *       Ywa_TxFullInit(&s_tx, YWA_TX_FORMAT_FIREWATER, 50U); // 20Hz 上传
 *       while (1)
 *       {
 *           // 1) 接收手机端下发的按键/滑条/手柄指令
 *           while (Ywa_UartReadByte(&b))
 *           {
 *               (void)Ywa_RxFullPushByte(b);
 *           }
 *
 *           // 2) 采集传感器并按周期上传给手机端绘制波形
 *           double values[3] = { Ywa_ReadTemp(), Ywa_ReadVolt(), Ywa_ReadRpm() };
 *           (void)Ywa_TxFullTask(&s_tx, Ywa_GetMillis(), values, 3);
 *       }
 *   }
 * ============================================================================= */
