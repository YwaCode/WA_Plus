/* =============================================================================
 * @file        Ywa_ProtocolTxFireWater.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（手机端 / PC）：FireWater 多通道上传例程
 *
 * @details     对应手机端调试页「数据格式 = FireWater 多通道」。
 *              上位机解析规则（Ywa_DebugDataEngine::parseFireWater）：
 *                1. 以 '\n' 切帧（建议 '\r\n' 结尾），忽略尾部 '\r'；
 *                2. 取「最后一个冒号」之后的文本作为数据区，因此可加任意前缀，
 *                   例如 "Ywa:"；也可省略前缀直接发数值；
 *                3. 数据区按逗号 / 空格分隔，所有字段必须能解析为数值；
 *                4. 通道自动命名为 ch0、ch1、ch2 ……（按帧内顺序）。
 *
 *              合法帧示例：
 *                Ywa:12.345,45.600,-8.200\r\n
 *                12.345 45.600 -8.200\r\n
 *              非法帧（会被整帧丢弃）：
 *                Ywa:12.3,abc,45.6\r\n     ← 含非数值字段
 *                Ywa:12.3V,45.6A\r\n       ← 数值后带单位
 *                Ywa:nan,45.6\r\n          ← NaN / 无穷
 *
 * @usage       1. 实现 Ywa_TxFireWaterWrite() 中的底层发送（UART / TCP / UDP / SPP）；
 *              2. 周期调用 Ywa_TxFireWaterSendFrame() 或 Ywa_TxFireWaterTick()；
 *              3. 建议发送周期 20~100ms（10~50Hz），上位机波形曲线更平滑。
 * ============================================================================= */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/** @brief 单帧文本缓冲上限（字节），须大于「前缀 + 全部通道数值 + \r\n」 */
#define YWA_TX_FIREWATER_FRAME_MAX   256
/** @brief 单帧支持的最大通道数 */
#define YWA_TX_FIREWATER_CH_MAX      32
/** @brief 默认帧前缀，可自由改为设备名；取最后一个冒号后作为数据区 */
#define YWA_TX_FIREWATER_DEFAULT_PREFIX   "Ywa"

/**
 * @brief  底层字节发送回调类型（由业务逻辑实现）
 * @param  data   待发送数据首地址
 * @param  len    待发送字节数
 * @return 实际成功发送的字节数；失败返回 0 或负值
 */
typedef int (*Ywa_TxFireWaterWriteFn)(const uint8_t *data, uint32_t len);

/**
 * @brief  底层发送函数：在此接入 HAL_UART_Transmit / send / esp_spp_write 等
 * @param  data   待发送缓冲区
 * @param  len    待发送长度
 * @return 实际写入字节数
 *
 * @note   STM32 HAL 示例：
 *           if (HAL_UART_Transmit(&huart2, (uint8_t*)data, len, 10) == HAL_OK)
 *               return (int)len;
 *           return 0;
 */
extern int Ywa_TxFireWaterWrite(const uint8_t *data, uint32_t len);

/**
 * @brief  判断 double 是否为有限数值（不依赖 math.h，避免嵌入式 -lm 链接负担）
 * @param  v 待检查数值
 * @return 1 = 有限数值；0 = NaN 或 ±Inf
 */
static int Ywa_TxIsFinite(double v)
{
    /* NaN 与自身不相等；超出 1e30 视为溢出/无穷，防止 snprintf 输出 inf */
    if (v != v)
    {
        return 0;
    }
    if ((v > 1e30) || (v < -1e30))
    {
        return 0;
    }
    return 1;
}

/**
 * @brief  组装并发送一帧 FireWater 多通道数据
 * @param  prefix   帧前缀（可传 NULL，使用默认 "Ywa"）；例如 "Ywa" 会发出 "Ywa:..."
 * @param  values   通道数值数组，下标即上位机通道号（values[0] → ch0）
 * @param  count    通道数量，范围 1 ~ YWA_TX_FIREWATER_CH_MAX
 * @return 实际发送的字节数；参数非法或底层发送失败返回 0
 *
 * @note   若使用 newlib-nano 且 %f 未生效，请在链接选项增加 -u _printf_float；
 *         或将 snprintf 中 "%.3f" 改为定点整数放大后以 "%d.%03ld" 输出。
 */
int Ywa_TxFireWaterSendFrame(const char *prefix, const double *values, int count)
{
    char  frame[YWA_TX_FIREWATER_FRAME_MAX];
    int   used = 0;
    int   i = 0;
    int   written = 0;

    if ((values == NULL) || (count <= 0) || (count > YWA_TX_FIREWATER_CH_MAX))
    {
        return 0;
    }

    /* 1) 附加前缀（若给定且非空），并以冒号与数据区隔开 */
    if ((prefix != NULL) && (prefix[0] != '\0'))
    {
        used = snprintf(frame, sizeof(frame), "%s:", prefix);
        if ((used < 0) || ((size_t)used >= sizeof(frame)))
        {
            return 0;
        }
    }

    /* 2) 逐通道写入数值，逗号分隔；任一数值非法则整帧放弃，避免上位机误解析 */
    for (i = 0; i < count; ++i)
    {
        int n = 0;

        if (!Ywa_TxIsFinite(values[i]))
        {
            return 0;
        }

        n = snprintf(frame + used, sizeof(frame) - (size_t)used,
                     "%s%.3f",
                     (i == 0) ? "" : ",",
                     values[i]);
        if ((n < 0) || ((size_t)(used + n) >= sizeof(frame)))
        {
            return 0;   /* 帧缓冲不足，防止截断出半帧 */
        }
        used += n;
    }

    /* 3) 统一以 \r\n 结束；上位机按 '\n' 切帧并自动去掉 '\r' */
    if ((size_t)(used + 2) >= sizeof(frame))
    {
        return 0;
    }
    frame[used++] = '\r';
    frame[used++] = '\n';

    /* 4) 交给底层链路一次性发出，保证一帧尽量不拆包 */
    written = Ywa_TxFireWaterWrite((const uint8_t *)frame, (uint32_t)used);
    return written;
}

/**
 * @brief  使用默认前缀 "Ywa" 发送多通道数据（常用入口）
 * @param  values 通道数值数组
 * @param  count  通道数量
 * @return 实际发送字节数，0 表示失败
 */
int Ywa_TxFireWaterSendChannels(const double *values, int count)
{
    return Ywa_TxFireWaterSendFrame(YWA_TX_FIREWATER_DEFAULT_PREFIX, values, count);
}

/**
 * @brief  按固定周期节流的发送入口（适合放在主循环或定时中断中）
 * @param  now_ms     当前系统毫秒计数（单调递增）
 * @param  period_ms  发送周期，建议 20~100ms
 * @param  last_ms    上一次成功发送的时间戳（由调用方保存并传入指针）
 * @param  values     通道数值数组
 * @param  count      通道数量
 * @return 实际发送字节数；未到周期或失败返回 0
 */
int Ywa_TxFireWaterTick(uint32_t now_ms, uint32_t period_ms,
                        uint32_t *last_ms, const double *values, int count)
{
    if ((last_ms == NULL) || (period_ms == 0U))
    {
        return 0;
    }
    if ((uint32_t)(now_ms - *last_ms) < period_ms)
    {
        return 0;   /* 未到发送时刻 */
    }

    *last_ms = now_ms;
    return Ywa_TxFireWaterSendChannels(values, count);
}

/* =============================================================================
 * 主循环集成示例（3 通道：温度 / 电压 / 转速）：
 *
 *   static uint32_t s_last_tx_ms = 0U;
 *   double channels[3] = { 36.5, 12.0, 1200.0 };
 *
 *   while (1)
 *   {
 *       uint32_t now_ms = Ywa_GetMillis();
 *       (void)Ywa_TxFireWaterTick(now_ms, 50U, &s_last_tx_ms, channels, 3);
 *       // 上位机波形图得到 ch0 / ch1 / ch2 三条实时曲线
 *   }
 * ============================================================================= */
