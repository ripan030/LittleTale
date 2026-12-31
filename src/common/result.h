#pragma once

#include <string>
#include <utility>

namespace littletales {

template <typename T, typename ErrorEnum>
struct Result {
    bool ok = false;
    T value{};
    ErrorEnum error = ErrorEnum::None;
    std::string message;

    static Result success(T val) {
        Result r;
        r.ok = true;
        r.value = std::move(val);
        r.error = ErrorEnum::None;
        return r;
    }

    static Result failure(ErrorEnum err, std::string msg) {
        Result r;
        r.ok = false;
        r.error = err;
        r.message = std::move(msg);
        return r;
    }
};

} // namespace littletales
