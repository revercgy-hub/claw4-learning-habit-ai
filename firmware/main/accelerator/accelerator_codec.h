// V6 Learning Accelerator v1 JSON wire codec (portable C++17).
// Strictly separated from sync/wire_codec.h (never reuses Today/Events batch).
#pragma once

#include <string>
#include <string_view>

#include "accelerator/accelerator_types.h"

namespace claw4::accelerator {

constexpr std::size_t kMaxAcceleratorJsonBytes = 32 * 1024;
constexpr std::size_t kMaxAcceleratorWriteBytes = 2048;

bool DecodeStudentsResponse(std::string_view json, StudentRoster& out);
bool DecodeSummaryResponse(std::string_view json, SummarySnapshot& out);
bool DecodeCardsResponse(std::string_view json, LessonResponse& out);
bool DecodeQuestionsResponse(std::string_view json, LessonResponse& out);
bool DecodeWriteResponse(std::string_view json, bool require_answer_result,
                         WriteResponse& out);
bool DecodeErrorResponse(std::string_view json, std::string& error_message);

std::string EncodeCardReviewRequest(const ItemVersion& version,
                                    const std::string& card_id,
                                    CardRating rating, const std::string* next_subject = nullptr);
std::string EncodeAnswerRequest(const ItemVersion& version,
                                const std::string& question_id,
                                int choice, const std::string* next_subject = nullptr);
// Returns empty string if task_id/mode violates contract
// (e.g. math without Normal/Hard or chinese/english with a mode).
std::string EncodeCheckinRequest(const ItemVersion& version,
                                 const std::string& task_id,
                                 MathCheckinMode mode = MathCheckinMode::None);

}  // namespace claw4::accelerator
