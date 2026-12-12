#include "Ffmpeg.h"

#include <cerrno>

namespace studio::media::detail {

std::string errorText(int averror) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    if (av_strerror(averror, buf, sizeof(buf)) < 0) {
        return "FFmpeg error " + std::to_string(averror);
    }
    return buf;
}

core::Error makeError(int averror, std::string_view what) {
    using core::ErrorCode;
    ErrorCode code = ErrorCode::Internal;
    if (averror == AVERROR_EXIT) {
        code = ErrorCode::Cancelled;
    } else if (averror == AVERROR(ENOENT)) {
        code = ErrorCode::NotFound;
    } else if (averror == AVERROR(EACCES) || averror == AVERROR(EPERM) || averror == AVERROR(EIO) ||
               averror == AVERROR(ENOSPC) || averror == AVERROR(EISDIR)) {
        code = ErrorCode::IoError;
    } else if (averror == AVERROR_INVALIDDATA || averror == AVERROR_DEMUXER_NOT_FOUND ||
               averror == AVERROR_DECODER_NOT_FOUND || averror == AVERROR_ENCODER_NOT_FOUND ||
               averror == AVERROR_MUXER_NOT_FOUND || averror == AVERROR_PATCHWELCOME ||
               averror == AVERROR(ENOSYS)) {
        code = ErrorCode::Unsupported;
    } else if (averror == AVERROR(EINVAL)) {
        code = ErrorCode::InvalidArgument;
    }
    return core::Error{code, std::string(what) + ": " + errorText(averror)};
}

std::string toUtf8(const std::filesystem::path& path) {
    const std::u8string u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::optional<core::Rational> toRational(AVRational r) {
    if (r.num <= 0 || r.den <= 0) {
        return std::nullopt;
    }
    return core::Rational(r.num, r.den);
}

int interruptCallback(void* opaque) noexcept {
    const auto* token = static_cast<const core::CancellationToken*>(opaque);
    return token && token->isCancelled() ? 1 : 0;
}

AVIOInterruptCB makeInterrupt(const core::CancellationToken& token) noexcept {
    AVIOInterruptCB cb{};
    cb.callback = &interruptCallback;
    cb.opaque = const_cast<core::CancellationToken*>(&token);  // read-only use in the callback
    return cb;
}

}  // namespace studio::media::detail
