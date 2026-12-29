/* =============================================================================
 * @file        Ywa_ProtocolTxKeyValue.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-29
 * @brief       WA+ 下位机 → 上位机（手机端 / PC）：KeyValue 键值对上传例程
 *
 * @details     对应手机端调试页「数据格式 = KeyValue 键值对」。
 *              上位机解析规则（Ywa_DebugDataEngine::parseKeyValue）：
 *                1. 以 '\n' 切帧（建议 '\r\n' 结尾），忽略尾部 '\r'；
 *                2. 逗号 ','、分号 ';'、空格都作为字段分隔符；
 *                3. 每个字段格式必须为「通道名=数值」，支持小数与负数；
 *                4. 通道名首次出现时，上位机会自动追加为新通道并绘制曲线；
 *                   后续帧按通道名匹配，缺席的通道自动补 0。
 *
 *              合法帧示例：
 *                ch0=12.345,ch1=45.600,ch2=-8.200\r\n
 *                temp=36.5 volt=12.0 rpm=1200\r\n
 *              非法帧（会被整帧丢弃）：
 *                temp=36.5,bad_field,volt=12.0\r\n   ← 字段缺少 '='
 *                temp=abc\r\n                        ← 数值不是数字
 *
 *              【重要建议】通道名与数量从头到尾保持固定，避免上位机通道
 *              列表随运行时间增长；名称只用英文字母 / 数字 / 下划线，
 *              禁止出现空格、逗号、分号、冒号、等号。
 *
 * @usage       1. 实现 Ywa_TxKeyValueWrite() 中的底层发送；
 *              2. 构造 Ywa_TxChannel_t 数组，调用 Ywa_TxKeyValueSendFrame()；
 *              3. 或调用 Ywa_TxKeyValueTick() 按固定周期自动上传。
 * ============================================================================= */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/** @brief 单帧文本缓冲上限（字节） */
#define YWA_TX_KEYVALUE_FRAME_MAX   256
/** @brief 单帧最大通道数量 */
#define YWA_TX_KEYVALUE_CH_MAX      32
/** @brief 单个通道名最大长度（不含结尾 '\0'） */
#define YWA_TX_KEYVALUE_NAME_MAX    24

/**
 * @brief  底层字节发送回调类型
 * @param  data 待发送缓冲区
 * @param  len  待发送字节数
 * @return 实际成功发送的字节数
 */
typedef int (*Ywa_TxKeyValueWriteFn)(const uint8_t *data, uint32_t len);

/**
 * @brief  单个上传通道描述
 */
typedef struct Ywa_TxChannel
{
    const char *name;   /**< 通道名，如 "temp" / "ch0"，须以 '\0' 结尾 */
    double      value;  /**< 该通道本帧的数值 */
} Ywa_TxChannel_t;

/**
 * @brief  底层发送函数：在此接入 HAL_UART_Transmit / send / esp_spp_write 等
 * @param  data 待发送缓冲区
 * @param  len  待发送长度
 * @return 实际写入字节数
 */
extern int Ywa_TxKeyValueWrite(const uint8_t *data, uint32_t len);

/**
 * @brief  校验通道名是否合法（长度、非空、不含解析分隔符与 '='）
 * @param  name 通道名
 * @return 1 = 合法；0 = 非法
 */
static int Ywa_TxKeyValueValidName(const char *name)
{
    size_t i = 0;
    size_t len = 0;

    if (name == NULL)
    {
        return 0;
    }
    len = strlen(name);
    if ((len == 0U) || (len > YWA_TX_KEYVALUE_NAME_MAX))
    {
        return 0;
    }

    for (i = 0U; i < len; ++i)
    {
        char c = name[i];
        if ((c == ' ') || (c == ',') || (c == ';') || (c == ':') ||
            (c == '=') || (c == '\r') || (c == '\n') || (c == '\t'))
        {
            return 0;
        }
    }
    return 1;
}

/**
 * @brief  判断 double 是否为有限数值（不依赖 math.h）
 * @param  v 待检查数值
 * @return 1 = 有限；0 = NaN 或 ±Inf
 */
static int Ywa_TxKeyValueIsFinite(double v)
{
    return ((v == v) && (v <= 1e30) && (v >= -1e30)) ? 1 : 0;
}

/**
 * @brief  将通道数组格式化为一行 KeyValue 文本（不含 \r\n）
 * @param  channels 通道数组
 * @param  count    通道数量
 * @param  out      输出缓冲区
 * @param  out_size 输出缓冲区字节数
 * @return 写入字符数（不含 '\0'）；参数非法或缓冲不足返回 0
 *
 * @note   可用于串口日志打印或先缓存后再统一发送。
 */
int Ywa_TxKeyValueBuildLine(const Ywa_TxChannel_t *channels, int count,
                            char *out, uint32_t out_size)
{
    int   used = 0;
    int   i = 0;
    char *end = NULL;

    if ((channels == NULL) || (out == NULL) || (out_size == 0U) ||
        (count <= 0) || (count > YWA_TX_KEYVALUE_CH_MAX))
    {
        return 0;
    }
    end = out + (out_size - 1U);   /* 预留结尾 '\0' 的空间 */

    for (i = 0; i < count; ++i)
    {
        int n = 0;

        if (!Ywa_TxKeyValueValidName(channels[i].name) ||
            !Ywa_TxKeyValueIsFinite(channels[i].value))
        {
            return 0;   /* 任一通道非法即放弃整帧，避免上位机丢弃半帧 */
        }

        n = snprintf(out + used, (size_t)(end - (out + used)),
                     "%s%s=%.3f",
                     (i == 0) ? "" : ",",
                     channels[i].name,
                     channels[i].value);
        if ((n < 0) || ((out + used + n) > end))
        {
            return 0;   /* 缓冲不足 */
        }
        used += n;
    }

    out[used] = '\0';
    return used;
}

/**
 * @brief  组装并发送一帧 KeyValue 键值对数据
 * @param  channels 通道数组（顺序固定，建议每帧一致）
 * @param  count    通道数量
 * @return 实际发送字节数；参数非法或发送失败返回 0
 */
int Ywa_TxKeyValueSendFrame(const Ywa_TxChannel_t *channels, int count)
{
    char frame[YWA_TX_KEYVALUE_FRAME_MAX];
    int  body_len = 0;

    body_len = Ywa_TxKeyValueBuildLine(channels, count,
                                       frame, sizeof(frame) - 2U);
    if (body_len <= 0)
    {
        return 0;
    }

    /* 统一以 \r\n 结束，上位机按 '\n' 切帧 */
    frame[body_len++] = '\r';
    frame[body_len++] = '\n';
    return Ywa_TxKeyValueWrite((const uint8_t *)frame, (uint32_t)body_len);
}

/**
 * @brief  按固定周期节流的发送入口
 * @param  now_ms     当前毫秒计数
 * @param  period_ms  上传周期，建议 20~100ms
 * @param  last_ms    上次发送时间戳（由调用方保存）
 * @param  channels   通道数组
 * @param  count      通道数量
 * @return 实际发送字节数；未到周期或失败返回 0
 */
int Ywa_TxKeyValueTick(uint32_t now_ms, uint32_t period_ms, uint32_t *last_ms,
                       const Ywa_TxChannel_t *channels, int count)
{
    if ((last_ms == NULL) || (period_ms == 0U))
    {
        return 0;
    }
    if ((uint32_t)(now_ms - *last_ms) < period_ms)
    {
        return 0;
    }

    *last_ms = now_ms;
    return Ywa_TxKeyValueSendFrame(channels, count);
}

/* =============================================================================
 * 主循环集成示例（3 个语义化通道）：
 *
 *   static uint32_t s_last_tx_ms = 0U;
 *   static const Ywa_TxChannel_t s_channels[3] = {
 *       { "temp", 36.5 },
 *       { "volt", 12.0 },
 *       { "rpm", 1200.0 }
 *   };
 *
 *   while (1)
 *   {
 *       // 先更新 s_channels[i].value，再周期发送
 *       (void)Ywa_TxKeyValueTick(Ywa_GetMillis(), 50U,
 *                                &s_last_tx_ms, s_channels, 3);
 *   }
 *   上位机波形图自动出现 temp / volt / rpm 三条命名通道曲线。
 * ============================================================================= */
