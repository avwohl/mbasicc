#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>

namespace mbasic {

using Listing = std::map<int, std::string>;
using Range = std::pair<int, int>;

int line_number(const std::string& text, std::optional<int> current = {});
Range line_range(const std::string& text, std::optional<int> current, bool deletion);
void delete_lines(Listing& lines, Range range);
int edit_line(Listing& lines, const std::string& line);
void renumber(Listing& lines, int first, int old, int step);
std::string program_path(const std::string& name);
void read_program(Listing& lines, const std::string& name, bool merge = false,
                  std::optional<Range> deletion = {}, bool exact_path = false);
void save_program(const Listing& lines, const std::string& name);
void rename_file(const std::string& from, const std::string& to);

} // namespace mbasic
