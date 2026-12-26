#include "i18n/problem.hh"

namespace sos::i18n {

std::string describe(const Problem& problem, const Translator& tr) {
  std::string line(tr(problem.text));
  if (!problem.detail.empty()) line.append(" (").append(problem.detail).append(")");
  return line;
}

}  // namespace sos::i18n
