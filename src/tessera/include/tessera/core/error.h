#pragma once

#include <tessera/core/log.h>
#include <tessera/pch.h>

#include <expected>
#include <format>
namespace Tessera {
enum ErrorCode {
  CouldBeAProblem = -1,
  None = 0,
  Exit,
  Unknown,
  InvalidArgument,
  InvalidStruct,
  FileNotFound,
  PlatformError,
  GraphicsError,
  FenceError,
  FenceTimeout,
  FeatureNotSupported
};

struct Error {
  ErrorCode code = ErrorCode::None;
  std::string message = {};
  ~Error() {}
  explicit inline operator bool() const noexcept {
    if (code == CouldBeAProblem)
      Tessera::logDebug(std::format("A potential error has occurred: {}", message));
    return code > 0;
  }

  [[nodiscard]] inline std::string ToString() {
    return std::format("Code {}: {}", static_cast<int>(code), message);
  }
};

template <typename T>
struct Result : std::expected<T, Error> {
  using Base = std::expected<T, Error>;

  // Success: only exactly T (const/ref ignored), no conversions.
  template <typename U>
    requires std::same_as<std::remove_cvref_t<U>, T>
  Result(U&& value) : Base(std::in_place, std::forward<U>(value)) {}

  // Failure: return err;
  Result(Error err)
    requires(!std::same_as<T, Error>)
      : Base(std::unexpect, std::move(err)) {
    TESSERA_ASSERT_MSG(this->error(), "Error got returned as result but the error is None");
  }

  // Optional: still accept std::unexpected(err) if you use it anywhere.
  Result(std::unexpected<Error> e) : Base(std::move(e)) {}
};
}  // namespace Tessera
