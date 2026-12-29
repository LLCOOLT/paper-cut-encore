#include "scrub.h"

#include "pcc/scrub.h"

namespace pce {
namespace reports {

std::string Scrub(std::string text) { return pcc::ScrubReportText(std::move(text)); }

}  // namespace reports
}  // namespace pce
