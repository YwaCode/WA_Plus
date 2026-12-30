/* =============================================================================
 * @file        Ywa_ProtocolTxVideo.c
 * @author      Ywa（YWACode）
 * @version     1.0.0
 * @date        2026-12-30
 * @brief       WA+ 下位机 → 上位机（手机 / PC）：JPEG 实时视频帧上传例程
 * @details     手机端进入「手柄控制台」并开启「视频」后，按以下任一格式发送 JPEG 即可实时显示：
 *              1) TCP（客户端 / 服务端）：[4 字节大端长度 len] + [JPEG(len 字节)]；
 *              2) UDP：10 字节 YV 分片头 + 分片载荷（<=1200B），
 *                 'Y''V'(2) + frameId(4B 大端) + fragIndex(2B 大端) + fragTotal(2B 大端)。
 *                 UDP 分片对象是完整 TCP 帧包（含 4 字节长度头），
 *                 接收端按 frameId 重组为帧包后再解码显示。
 *              视频帧是二进制数据，不要混入文本行解析；单帧建议 10~20fps，JPEG 长边建议 640~1280。
 * @usage       1. TCP：调用 Ywa_TxVideoTcpSendJpeg(fd, jpeg, len)；
 *              2. UDP：调用 Ywa_TxVideoUdpSendJpeg(jpeg, len)，底层由
 *                 Ywa_RxLinkUdpSend() 发往手机端 IP:UDP 端口（与文本调试同一目标）；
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
 * @brief 底层 UDP 数据报发送函数：由业务层绑定到实际 socket（发送到手机 / PC 的 UDP 端口）
 * @param data 待发送缓冲区
 * @param len  待发送字节数
 * @return 0 = 成功；-1 = 失败
 */
extern int Ywa_RxLinkUdpSend(const void *data, uint32_t len);

/** @brief 写入 16 位大端整数 */
static void Ywa_TxVideoPutBe16(uint8_t *dst, uint16_t v)
{
    dst[0] = (uint8_t)(v >> 8);
    dst[1] = (uint8_t)(v & 0xFFU);
}

/** @brief 写入 32 位大端整数 */
static void Ywa_TxVideoPutBe32(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)(v >> 24);
    dst[1] = (uint8_t)((v >> 16) & 0xFFU);
    dst[2] = (uint8_t)((v >> 8) & 0xFFU);
    dst[3] = (uint8_t)(v & 0xFFU);
}

/**
 * @brief  TCP 可靠写满全部字节（send 可能只写入一部分）
 * @param fd  已连接的 TCP socket
 * @param buf 待发送缓冲区
 * @param len 待发送字节数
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
 * @param fd   已连接的 TCP socket（手机端作为 TCP 服务端时即 accept 得到的客户端 fd）
 * @param jpeg 完整 JPEG 数据首地址
 * @param len  JPEG 字节数
 * @return 0 = 成功；-1 = 发送失败
 */
static int Ywa_TxVideoTcpSendJpeg(int fd, const uint8_t *jpeg, uint32_t len)
{
    if (jpeg == NULL || len == 0U) return -1;
    uint8_t hdr[4];
    Ywa_TxVideoPutBe32(hdr, len);
    if (Ywa_TxVideoWriteAll(fd, hdr, sizeof(hdr)) != 0) return -1;
    return Ywa_TxVideoWriteAll(fd, jpeg, len);
}

/**
 * @brief  UDP 自动分片发送一帧 JPEG（YV 10 字节头）
 * @param jpeg 完整 JPEG 数据首地址
 * @param len  JPEG 字节数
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
    Ywa_TxVideoPutBe32(datagram + 2, s_ywa_video_frame_id);

    for (uint32_t idx = 0U; idx < total; ++idx)
    {
        uint32_t offset = idx * YWA_TX_VIDEO_UDP_PAYLOAD_MAX;
        uint32_t chunk  = packet_len - offset;
        if (chunk > YWA_TX_VIDEO_UDP_PAYLOAD_MAX)
        {
            chunk = YWA_TX_VIDEO_UDP_PAYLOAD_MAX;
        }
        Ywa_TxVideoPutBe16(datagram + 6, (uint16_t)idx);
        Ywa_TxVideoPutBe16(datagram + 8, (uint16_t)total);

        if (idx == 0U)
        {
            /* 第 0 片：先写 4 字节大端总长度，再拷贝 JPEG 前段 */
            Ywa_TxVideoPutBe32(datagram + YWA_TX_VIDEO_YV_HEADER_SIZE, packet_len);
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
