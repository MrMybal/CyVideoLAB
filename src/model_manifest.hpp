#pragma once

#include <cyvideolab/models.hpp>

namespace cyvideolab::detail {

[[nodiscard]] std::string validate_model_spec(const ModelSpec& model);

} // namespace cyvideolab::detail
