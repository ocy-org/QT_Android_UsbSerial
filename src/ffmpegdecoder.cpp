#include "ffmpegdecoder.h"
#include <QThread>
#include <QDateTime>
#include <QDebug>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
}

FFmpegDecoder::FFmpegDecoder(QObject *parent) : QObject(parent)
{
    // ★ 网络模块只在进程生命周期初始化一次，绝不 deinit
    std::call_once(m_netInitOnce, []{ avformat_network_init(); });
}

FFmpegDecoder::~FFmpegDecoder()
{
    stop();
}

void FFmpegDecoder::start(const QString &url)
{
    stop();                          // 先确保旧线程完全退出

    m_running = true;
    emit statusChanged("正在连接 " + url + " ...");
    m_worker = QThread::create([this, url]{ run(url); });
    connect(m_worker, &QThread::finished, m_worker, &QThread::deleteLater);
    m_worker->start();
}

void FFmpegDecoder::stop()
{
    m_recording = false;
    m_running = false;               // ★ 中断回调立即打断阻塞中的读包/连接
    if (m_worker) {
        m_worker->wait(6000);        // 中断回调生效后线程会快速退出
        m_worker = nullptr;
    }
    emit statusChanged("已停止");
}

// ── 录像控制 ──
void FFmpegDecoder::startRecord(const QString &path)
{
    { QMutexLocker l(&m_ctlMtx); m_pendingRecordPath = path; }
    m_recording = true;
    emit recordChanged(true);
}

void FFmpegDecoder::stopRecord()
{
    m_recording = false;
    emit recordChanged(false);
}

// ── 拍照 ──
bool FFmpegDecoder::capturePhoto(const QString &path)
{
    QImage img;
    { QMutexLocker l(&m_ctlMtx); img = m_lastFrame; }
    if (img.isNull()) {
        emit statusChanged("拍照失败: 尚未收到视频帧");
        return false;
    }
    if (!img.save(path, "JPEG", 92)) {
        emit statusChanged("拍照失败: 无法写入 " + path);
        return false;
    }
    emit photoSaved(path);
    emit statusChanged("已保存照片: " + path);
    return true;
}

// ───────────────────── 解码线程 ─────────────────────
// ★ AVIO 中断回调：m_running=false 时让 FFmpeg 立刻中止阻塞操作
static int interruptCb(void *opaque)
{
    auto running = static_cast<std::atomic<bool> *>(opaque);
    return running->load() ? 0 : 1;   // 1 = 中止
}

void FFmpegDecoder::run(const QString &url)
{
    // ★ 重入保护：确保同一时刻只有一个解码线程
    std::unique_lock<std::mutex> runLock(m_runMtx, std::try_to_lock);
    if (!runLock.owns_lock()) {
        m_running = false;
        return;
    }

    AVFormatContext *fmt = nullptr;
    AVCodecContext  *dec = nullptr;
    SwsContext      *sws = nullptr;
    AVPacket *pkt = nullptr;
    AVFrame  *frm = nullptr, *rgb = nullptr;
    AVFormatContext *out = nullptr;
    bool muxOpen = false;
    int videoIdx = -1;

    auto closeMux = [&](){
        if (out) {
            if (muxOpen) av_write_trailer(out);
            if (out->pb) avio_closep(&out->pb);
            avformat_free_context(out);
            out = nullptr;
            muxOpen = false;
        }
    };

    // ── 连接：协议选项（rtsp/rtmp 都支持）──
    fmt = avformat_alloc_context();
    // ★ 注册中断回调，stop() 置 m_running=false 后立即中止连接/读包
    AVIOInterruptCB cb = { interruptCb, &m_running };
    fmt->interrupt_callback = cb;

    const QByteArray urlUtf8 = url.toUtf8();
    AVDictionary *opts = nullptr;
    const bool isRtsp = url.startsWith("rtsp://", Qt::CaseInsensitive);
    if (isRtsp) {
        av_dict_set(&opts, "rtsp_transport", "tcp", 0);
        av_dict_set(&opts, "stimeout", "5000000", 0);
    }
    av_dict_set(&opts, "buffer_size", "1024000", 0);

    if (avformat_open_input(&fmt, urlUtf8.constData(), nullptr, &opts) < 0) {
        av_dict_free(&opts);
        // 注意：open 失败时 fmt 可能已被释放，也可能没有；统一置空
        if (fmt) avformat_free_context(fmt);
        if (!m_running) return;      // 用户主动停止，不算错误
        emit statusChanged("错误: 无法打开流 " + url
                           + "（请确认手机与流服务器在同一网络）");
        return;
    }
    av_dict_free(&opts);

    if (avformat_find_stream_info(fmt, nullptr) < 0) {
        emit statusChanged("错误: 无法获取流信息");
        avformat_close_input(&fmt);
        return;
    }

    for (unsigned i = 0; i < fmt->nb_streams; ++i)
        if (fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) { videoIdx = i; break; }
    if (videoIdx < 0) { emit statusChanged("错误: 没有视频流"); avformat_close_input(&fmt); return; }

    const AVCodec *codec = avcodec_find_decoder(fmt->streams[videoIdx]->codecpar->codec_id);
    if (!codec) { emit statusChanged("错误: 找不到视频解码器"); avformat_close_input(&fmt); return; }

    dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(dec, fmt->streams[videoIdx]->codecpar);
    if (avcodec_open2(dec, codec, nullptr) < 0) {
        emit statusChanged("错误: 解码器初始化失败");
        avcodec_free_context(&dec); avformat_close_input(&fmt);
        return;
    }

    const int w = dec->width, h = dec->height;
    sws = sws_getContext(w, h, dec->pix_fmt, w, h, AV_PIX_FMT_RGBA,
                         SWS_BILINEAR, nullptr, nullptr, nullptr);
    pkt = av_packet_alloc();
    frm = av_frame_alloc();
    rgb = av_frame_alloc();
    av_image_alloc(rgb->data, rgb->linesize, w, h, AV_PIX_FMT_RGBA, 1);

    emit statusChanged(QString("播放中 %1x%2").arg(w).arg(h));
    const AVRational inTb = fmt->streams[videoIdx]->time_base;
    qint64 lastEmit = 0;

    while (m_running && av_read_frame(fmt, pkt) >= 0) {

        // 录像：packet copy 直写 MP4
        if (pkt->stream_index == videoIdx) {
            if (m_recording && !muxOpen) {
                QString path;
                { QMutexLocker l(&m_ctlMtx); path = m_pendingRecordPath; }

                if (avformat_alloc_output_context2(&out, nullptr, nullptr,
                                                   path.toUtf8().constData()) < 0 || !out) {
                    emit recordError("无法创建输出文件 " + path);
                    m_recording = false;
                    emit recordChanged(false);
                } else {
                    AVStream *vs = avformat_new_stream(out, nullptr);
                    avcodec_parameters_copy(vs->codecpar, fmt->streams[videoIdx]->codecpar);
                    vs->codecpar->codec_tag = 0;
                    vs->time_base = inTb;
                    if (!(out->oformat->flags & AVFMT_NOFILE))
                        avio_open(&out->pb, path.toUtf8().constData(), AVIO_FLAG_WRITE);
                    if (avformat_write_header(out, nullptr) < 0) {
                        emit recordError("写文件头失败 " + path);
                        closeMux();
                        m_recording = false;
                        emit recordChanged(false);
                    } else {
                        muxOpen = true;
                        emit statusChanged("录像中: " + path);
                    }
                }
            }

            if (muxOpen) {
                if (m_recording) {
                    AVPacket op = *pkt;
                    op.pts = av_rescale_q_rnd(pkt->pts, inTb, out->streams[0]->time_base, AV_ROUND_NEAR_INF);
                    op.dts = av_rescale_q_rnd(pkt->dts, inTb, out->streams[0]->time_base, AV_ROUND_NEAR_INF);
                    op.duration = av_rescale_q(pkt->duration, inTb, out->streams[0]->time_base);
                    op.pos = -1;
                    if (av_interleaved_write_frame(out, &op) < 0) {
                        emit recordError("写帧失败，录像已停止");
                        closeMux();
                        m_recording = false;
                        emit recordChanged(false);
                    }
                } else {
                    closeMux();
                    emit statusChanged("录像已保存");
                }
            }
        }

        // 解码显示路径
        if (pkt->stream_index == videoIdx && avcodec_send_packet(dec, pkt) == 0) {
            while (m_running && avcodec_receive_frame(dec, frm) == 0) {
                sws_scale(sws, frm->data, frm->linesize, 0, h, rgb->data, rgb->linesize);

                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                if (now - lastEmit >= 33) {
                    lastEmit = now;
                    QImage img = QImage(rgb->data[0], w, h, rgb->linesize[0],
                                        QImage::Format_RGBA8888).copy();
                    { QMutexLocker l(&m_ctlMtx); m_lastFrame = img; }
                    emit frameReady(img);
                }
                av_frame_unref(frm);
            }
        }
        av_packet_unref(pkt);
    }

    closeMux();
    if (m_running) emit statusChanged("流已断开");
    m_running = false;

    sws_freeContext(sws);
    avcodec_free_context(&dec);
    avformat_close_input(&fmt);
    av_packet_free(&pkt);
    av_frame_free(&frm);
    av_frame_free(&rgb);
    // ★ 已删除 avformat_network_deinit() —— 全局状态不能在线程退出时拆
}
