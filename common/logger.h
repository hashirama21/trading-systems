#pragma once

#include <string>

#include "quill/Backend.h"
#include "quill/Frontend.h"
#include "quill/LogMacros.h"
#include "quill/Logger.h"
#include "quill/sinks/FileSink.h"

namespace Common {
    inline void startLoggingBackend() {
        quill::BackendOptions opts;
        quill::Backend::start(opts);
    }

    inline auto createLogger(const std::string& name, const std::string& filename) -> quill::Logger* {
        auto sink = quill::Frontend::create_or_get_sink<quill::FileSink>(filename);
        return quill::Frontend::create_or_get_logger(name, std::move(sink));
    }
}
