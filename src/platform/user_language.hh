#pragma once
#include "i18n/language.hh"

namespace sos::platform {

// The language of Windows, or English when the hub does not speak it.
[[nodiscard]] i18n::Language user_language();

}  // namespace sos::platform
