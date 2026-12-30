/* =============================================================================
 * @file        Ywa_ProtocolTxAudio.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-30
 * @brief       WA+ 下位机 → 上位机（手机 / PC）：YAUD PCM 实时音频包上传例程
 * @details     音频包格式（共 10 字节头 + PCM）：
 *                'Y''A''U''D'(4B) + sampleRate(4B 大端) + channels(1B)
 *                + sampleFormat(1B) + PCM 数据
 *              sampleFormat 对应 Qt6 QAudioFormat::SampleFormat 枚举：
 *                1 = UInt8（1 字节/采样），2 = Int16（2 字节/采样，最常用），
 *                3 = Int32（手机端 Android AudioTrack 不支持，请勿使用），
 *                4 = Float32（4 字节/采样）。
 *              TCP 链路外层再套 4 字节大端长度（与 Ywa_ProtocolTxVideo.c 一致）；
 *              UDP 链路直接把整个 YAUD 包作为一个数据报发送。
 * @usage       1. 手机端进入「手柄控制台」并开启「声音」；
 *              2. 采集一帧 PCM 后调用 Ywa_TxAudioSendPcm()：
 *                 TCP 传入已连接 fd 并置 is_tcp = 1；
 *                 UDP 传入任意 fd 并置 is_tcp = 0（实际由 Ywa_RxLinkUdpSend 发送）；
 *              3. 建议每 20~40ms 发一包（如 16000Hz 单声道 Int16、每包 320 帧 = 640 字节）。
 * ============================================================================= */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>   /* lwIP 下用 <lwip/sockets.h> */

/** @brief YAUD 魔数与帧头长度 */
#define YWA_TX_AUDIO_MAGIC0             'Y'
#define YWA_TX_AUDIO_MAGIC1             'A'
#define YWA_TX_AUDIO_MAGIC2             'U'
#define YWA_TX_AUDIO_MAGIC3             'D'
#define YWA_TX_AUDIO_HEADER_SIZE        10U
/** @brief 单个音频包最大 PCM 载荷（字节），可按缓冲调整 */
#define YWA_TX_AUDIO_PCM_MAX            1024U

/** @brief Qt6 QAudioFormat::SampleFormat 枚举值 */
#define YWA_TX_AUDIO_FMT_UINT8          1U
#define YWA_TX_AUDIO_FMT_INT16          2U
#define YWA_TX_AUDIO_FMT_FLOAT32        4U

/**
 * @brief 底层 UDP 数据报发送函数：由业务层绑定到实际 socket（发送到手机 / PC 的 UDP 端口）
 * @return 0 = 成功；-1 = 失败
 */
extern int Ywa_RxLinkUdpSend(const void *data, uint32_t len);

/** @brief 写入 32 位大端整数 */
static void Ywa_TxAudioPutBe32(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)(v >> 24);
    dst[1] = (uint8_t)((v >> 16) & 0xFFU);
    dst[2] = (uint8_t)((v >> 8) & 0xFFU);
    dst[3] = (uint8_t)(v & 0xFFU);
}

/**
 * @brief TCP 可靠写满全部字节（与 Ywa_ProtocolTxVideo.c 中同名函数逻辑一致，此处独立实现）
 * @return 0 = 成功；-1 = 对端断开或出错
 */
static int Ywa_TxAudioWriteAll(int fd, const uint8_t *buf, uint32_t len)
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
 * @brief  封装并发送一帧 YAUD 音频包
 * @param  pcm            PCM 采样数据首地址（多声道交错排列）
 * @param  frames         采样帧数（每个声道各占一个采样）
 * @param  sample_rate    采样率，例如 16000 / 44100 / 48000 Hz
 * @param  channels       声道数，1 = 单声道，2 = 立体声
 * @param  sample_format  QAudioFormat::SampleFormat 枚举值：1=UInt8，2=Int16，4=Float32
 * @param  is_tcp         1 = TCP（外层加 4 字节长度）；0 = UDP 直接发数据报
 * @param  fd             TCP 已连接 socket（is_tcp = 1 时有效）
 * @return 0 = 成功；-1 = 参数非法或底层发送失败
 */
static int Ywa_TxAudioSendPcm(const void *pcm, uint32_t frames,
                              uint32_t sample_rate, uint8_t channels,
                              uint8_t sample_format, int is_tcp, int fd)
{
    if (pcm == NULL || frames == 0U || channels == 0U || channels > 2U)
    {
        return -1;
    }
    uint32_t bytes_per_sample = 0U;
    if (sample_format == YWA_TX_AUDIO_FMT_UINT8)
    {
        bytes_per_sample = 1U;
    }
    else if (sample_format == YWA_TX_AUDIO_FMT_INT16)
    {
        bytes_per_sample = 2U;
    }
    else if (sample_format == YWA_TX_AUDIO_FMT_FLOAT32)
    {
        bytes_per_sample = 4U;
    }
    else
    {
        return -1;   /* Int32 等格式手机端不支持 */
    }

    uint32_t pcm_bytes = frames * (uint32_t)channels * bytes_per_sample;
    if (pcm_bytes > YWA_TX_AUDIO_PCM_MAX)
    {
        return -1;
    }

    uint8_t packet[YWA_TX_AUDIO_HEADER_SIZE + YWA_TX_AUDIO_PCM_MAX];
    packet[0] = YWA_TX_AUDIO_MAGIC0;
    packet[1] = YWA_TX_AUDIO_MAGIC1;
    packet[2] = YWA_TX_AUDIO_MAGIC2;
    packet[3] = YWA_TX_AUDIO_MAGIC3;
    Ywa_TxAudioPutBe32(packet + 4, sample_rate);
    packet[8] = channels;
    packet[9] = sample_format;
    memcpy(packet + YWA_TX_AUDIO_HEADER_SIZE, pcm, pcm_bytes);

    uint32_t packet_len = YWA_TX_AUDIO_HEADER_SIZE + pcm_bytes;
    if (is_tcp)
    {
        uint8_t len_hdr[4];
        Ywa_TxAudioPutBe32(len_hdr, packet_len);
        if (Ywa_TxAudioWriteAll(fd, len_hdr, sizeof(len_hdr)) != 0) return -1;
        return Ywa_TxAudioWriteAll(fd, packet, packet_len);
    }
    return Ywa_RxLinkUdpSend(packet, packet_len);
}
