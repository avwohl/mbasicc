#include "mbasic/runtime.hpp"
#include <algorithm>
#include <cmath>

namespace mbasic {

// ============================================================================
// StatementTable
// ============================================================================

const std::string StatementTable::empty_string_;

// Each counter in NEXT J,I has its own continuation position.
static void split_next(std::vector<Stmt>& statements) {
    for (size_t i = 0; i < statements.size(); ++i) {
        auto next = std::get_if<std::unique_ptr<NextStmt>>(&statements[i]);
        if (!next || (*next)->variables.size() < 2) continue;
        auto vars = std::move((*next)->variables);
        (*next)->variables.push_back(vars.front());
        for (size_t j = 1; j < vars.size(); ++j) {
            auto item = std::make_unique<NextStmt>();
            item->variables.push_back(vars[j]);
            ++i;
            statements.insert(statements.begin() + i, Stmt{std::move(item)});
        }
    }
}

void StatementTable::index_line(Line& line) {
    int n = line.line_number;
    int slot = 0;
    // Keep each sequence contiguous. The last statement of an arm rejoins its parent.
    auto add = [&](auto& self, std::vector<Stmt>& body, int parent) -> int {
        if (body.empty()) return -1;
        split_next(body);
        int start = slot;
        if (parent >= 0) branch_start_[{n,start}] = parent;
        for (auto& stmt : body) table_[{n,slot++}] = &stmt;
        branch_end_[{n,slot-1}] = parent;
        int pos = start;
        for (auto& stmt : body) {
            if (auto branch = std::get_if<std::unique_ptr<IfStmt>>(&stmt)) {
                (*branch)->then_slot = self(self, (*branch)->then_stmts, pos);
                (*branch)->else_slot = self(self, (*branch)->else_stmts, pos);
            }
            ++pos;
        }
        return start;
    };
    add(add, line.statements, -1);
}

void StatementTable::build(Program& program) {
    table_.clear();
    branch_end_.clear();
    branch_start_.clear();
    merged_lines_.clear();
    line_first_stmt_.clear();
    line_numbers_.clear();
    line_text_.clear();
    for (auto& line : program.lines) {
        int n = line.line_number;
        line_numbers_.push_back(n);
        line_first_stmt_[n] = 0;
        line_text_[n] = line.source_text;
        index_line(line);
    }
    std::sort(line_numbers_.begin(), line_numbers_.end());
}

void StatementTable::set_direct(Line& line) {
    line.line_number = -1;
    table_.erase(table_.begin(), table_.lower_bound({0,0}));
    branch_end_.erase(branch_end_.begin(), branch_end_.lower_bound({0,0}));
    branch_start_.erase(branch_start_.begin(), branch_start_.lower_bound({0,0}));
    index_line(line);
}

void StatementTable::merge(Program& program) {
    for (auto& line : program.lines) {
        int n = line.line_number;
        table_.erase(table_.lower_bound({n,0}), table_.lower_bound({n+1,0}));
        branch_end_.erase(branch_end_.lower_bound({n,0}), branch_end_.lower_bound({n+1,0}));
        branch_start_.erase(branch_start_.lower_bound({n,0}), branch_start_.lower_bound({n+1,0}));
        auto pos = std::lower_bound(line_numbers_.begin(), line_numbers_.end(), n);
        if (pos == line_numbers_.end() || *pos != n) line_numbers_.insert(pos,n);
        line_first_stmt_[n] = 0;
        line_text_[n] = line.source_text;
        merged_lines_.push_back(std::make_unique<Line>(std::move(line)));
        index_line(*merged_lines_.back());
    }
}

Stmt* StatementTable::get(const PC& pc) {
    auto it = table_.find({pc.line, pc.stmt});
    return (it != table_.end()) ? it->second : nullptr;
}

PC StatementTable::first() const {
    if (line_numbers_.empty()) {
        return PC::halted();
    }
    return PC::running_at(line_numbers_.front(), 0);
}

PC StatementTable::next(const PC& current) const {
    auto end = branch_end_.find({current.line, current.stmt});
    if (end == branch_end_.end()) return PC::running_at(current.line, current.stmt+1);
    if (end->second >= 0) return next(PC::running_at(current.line, end->second));
    if (current.line < 0) return PC::halted();

    // Find next line
    auto line_it = std::upper_bound(line_numbers_.begin(), line_numbers_.end(), current.line);
    if (line_it == line_numbers_.end()) {
        return PC::halted();
    }

    return PC::running_at(*line_it, 0);
}

// RESUME retries the IF for the first statement in an arm. A colon starts a new statement.
PC StatementTable::retry(PC failed) const {
    for (;;) {
        auto it = branch_start_.find({failed.line, failed.stmt});
        if (it == branch_start_.end()) return failed;
        failed.stmt = it->second;
    }
}

PC StatementTable::find_line(int line_num) const {
    auto it = line_first_stmt_.find(line_num);
    if (it == line_first_stmt_.end()) {
        return PC::halted(StopReason::ERROR);
    }
    return PC::running_at(line_num, it->second);
}

bool StatementTable::valid(const PC& pc) const {
    return pc.is_running() && table_.find({pc.line, pc.stmt}) != table_.end();
}

const std::string& StatementTable::line_text(int line_num) const {
    auto it = line_text_.find(line_num);
    return (it != line_text_.end()) ? it->second : empty_string_;
}

// ============================================================================
// Runtime
// ============================================================================

Runtime::Runtime() {
    reset();
}

void Runtime::load(Program& program) {
    statements.build(program);
    collect_data(program);
    user_functions.clear();
    pc = statements.first();
}

void Runtime::close_files() {
    files.clear();
    modes.clear();
    columns.clear();
}

void Runtime::reset(bool keep_files) {
    variables_.clear();
    arrays_.clear();
    locals.clear();
    user_functions.clear();
    def_type_map.clear();
    array_base = 0;
    base_declared = false;
    pc = statements.first();
    next_pc.reset();
    exec_stack.clear();
    for_states.clear();
    data_ptr = 0;
    break_requested = false;
    error_handler_line.reset();
    error_handler_is_gosub = false;
    error_pc.reset();
    last_error_code = last_error_line = 0;
    random = RandomSequence{};
    if (!keep_files) {
        close_files();
        field_buffers.clear();
    }
}

void Runtime::clear() {
    reset();
    data_values.clear();
    data_lines.clear();
    data_line_map.clear();
    breakpoints.clear();
    trace_on = false;
}

// The scanner finds declarations at line starts and after colons, even in a skipped arm.
template<class Visit>
static void declarations(std::vector<Stmt>& body, Visit& visit, bool nested = false) {
    for (size_t i = 0; i < body.size(); ++i) {
        auto& stmt = body[i];
        if (!nested || i > 0) visit(stmt);
        if (auto branch = std::get_if<std::unique_ptr<IfStmt>>(&stmt)) {
            declarations((*branch)->then_stmts, visit, true);
            declarations((*branch)->else_stmts, visit, true);
        }
    }
}

void Runtime::retain_common(Program& source, bool all, bool merge) {
    std::set<std::string> keep;
    if (!all) {
        for (auto& line : source.lines) {
            auto collect = [&](Stmt& stmt) {
                auto common = std::get_if<std::unique_ptr<CommonStmt>>(&stmt);
                if (!common) return;
                for (auto name : (*common)->variables) {
                    bool array = name.back() == ')';
                    if (array) name.resize(name.size()-2);
                    auto id = key(name);
                    if (!(array ? arrays_.count(id) : variables_.count(id)) ||
                        !keep.insert(id + (array ? "()" : "")).second)
                        fail(ErrorCode::ILLEGAL_FUNCTION_CALL, line.line_number);
                }
            };
            declarations(line.statements, collect);
        }
    }

    auto vars = std::move(variables_);
    auto arrays = std::move(arrays_);
    auto defaults = def_type_map;
    const int base = array_base;
    bool declared = base_declared;
    reset(merge);
    if (merge) {
        for (auto& entry : field_buffers) {
            auto& fields = entry.second.fields;
            for (auto it = fields.begin(); it != fields.end(); ) {
                if (all || keep.count(it->first)) ++it;
                else it = fields.erase(it);
            }
        }
        def_type_map = std::move(defaults);
        array_base = base;
        base_declared = declared;
    }
    for (auto& [id, value] : vars)
        if (all || keep.count(id)) variables_.emplace(id, std::move(value));
    for (auto& [id, array] : arrays) {
        if (!all && !keep.count(id + "()")) continue;
        for (int& limit : array.dimensions) limit -= base - array_base;
        arrays_.emplace(id, std::move(array));
    }
}

// ============================================================================
// Variable Access
// ============================================================================

std::string Runtime::key(const std::string& name) const {
    if (name.empty() || std::string("%!#$").find(name.back()) != std::string::npos) return name;
    return name + type_suffix(resolve_type(name));
}

Value Runtime::get_variable(const std::string& name) {
    if (name == "err%") return static_cast<int16_t>(last_error_code);
    if (name == "erl%") return static_cast<double>(last_error_line);
    auto id = key(name);
    auto local = locals.find(id);
    if (local != locals.end()) return local->second;
    return variables_.try_emplace(id, default_for_type(resolve_type(id))).first->second;
}

void Runtime::set_variable(const std::string& name, const Value& value) {
    auto id = key(name);
    Value converted = coerce_to(value, resolve_type(id));
    for (auto& entry : field_buffers) entry.second.fields.erase(id);
    variables_[id] = std::move(converted);
}

void Runtime::refresh_fields(int number) {
    auto& buf = field_buffers.at(number);
    for (const auto& [id, pos] : buf.fields) {
        auto [offset, width] = pos;
        if (offset + width <= static_cast<int>(buf.buffer.size()))
            variables_[id] = std::string(buf.buffer.begin()+offset, buf.buffer.begin()+offset+width);
    }
}

void Runtime::set_field(const std::string& name, const std::string& text) {
    auto id = key(name);
    for (auto& [number, buf] : field_buffers) {
        auto field = buf.fields.find(id);
        if (field == buf.fields.end()) continue;
        auto [offset, width] = field->second;
        if (static_cast<int>(text.size()) != width || offset+width > static_cast<int>(buf.buffer.size()))
            fail(ErrorCode::FIELD_OVERFLOW);
        std::copy(text.begin(), text.end(), buf.buffer.begin()+offset);
        refresh_fields(number);
        return;
    }
    set_variable(id, text);
}

bool Runtime::has_variable(const std::string& name) const {
    return variables_.count(key(name)) != 0;
}

// ============================================================================
// Array Access
// ============================================================================

Value Runtime::get_array(const std::string& name, const std::vector<int>& indices) {
    auto it = arrays_.find(key(name));
    if (it == arrays_.end()) {
        // Auto-dimension array with default size (10 per dimension)
        std::vector<int> dims(indices.size(), 10);
        dim_array(name, dims, resolve_type(name));
        it = arrays_.find(key(name));
    }

    const auto& arr = it->second;
    size_t idx = array_index(arr, indices);
    return arr.data[idx];
}

void Runtime::set_array(const std::string& name, const std::vector<int>& indices, const Value& value) {
    auto it = arrays_.find(key(name));
    if (it == arrays_.end()) {
        // Auto-dimension array
        std::vector<int> dims(indices.size(), 10);
        dim_array(name, dims, resolve_type(name));
        it = arrays_.find(key(name));
    }

    auto& arr = it->second;
    size_t idx = array_index(arr, indices);
    arr.data[idx] = coerce_to(value, arr.type);
}

void Runtime::dim_array(const std::string& name, const std::vector<int>& dimensions, VarType type) {
    if (arrays_.find(key(name)) != arrays_.end()) {
        throw RuntimeError(ErrorCode::DUPLICATE_DEFINITION,
                          "Array already dimensioned: " + name);
    }

    ArrayData arr;
    arr.dimensions = dimensions;
    arr.type = type;

    // Check each dimension before allocation.
    size_t total = 1;
    for (int dim : dimensions) {
        if (dim < array_base) fail(ErrorCode::SUBSCRIPT_OUT_OF_RANGE);
        size_t count = static_cast<size_t>(dim) + 1 - array_base;
        if (total > arr.data.max_size() / count) fail(ErrorCode::OUT_OF_MEMORY);
        total *= count;
    }

    // Initialize with default values
    arr.data.resize(total, default_for_type(type));
    arrays_[key(name)] = std::move(arr);
}

void Runtime::erase_array(const std::string& name) {
    if (!arrays_.erase(key(name))) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
}

bool Runtime::has_array(const std::string& name) const {
    return arrays_.find(key(name)) != arrays_.end();
}

size_t Runtime::array_index(const ArrayData& arr, const std::vector<int>& indices) const {
    if (indices.size() != arr.dimensions.size()) {
        throw RuntimeError(ErrorCode::SUBSCRIPT_OUT_OF_RANGE,
                          "Wrong number of subscripts");
    }

    size_t idx = 0;
    size_t multiplier = 1;

    for (size_t i = 1; i <= indices.size(); ++i) {
        int index = indices[i - 1] - array_base;
        int dim = arr.dimensions[i - 1] + 1 - array_base;

        if (index < 0 || index >= dim) {
            throw RuntimeError(ErrorCode::SUBSCRIPT_OUT_OF_RANGE,
                              "Subscript out of range");
        }

        idx += index * multiplier;
        multiplier *= dim;
    }

    return idx;
}

// ============================================================================
// DATA/READ
// ============================================================================

void Runtime::collect_data(Program& program) {
    data_values.clear();
    data_lines.clear();
    data_line_map.clear();
    for (auto& line : program.lines) {
        data_line_map[line.line_number] = data_values.size();
        auto collect = [&](Stmt& stmt) {
            if (auto data = std::get_if<std::unique_ptr<DataStmt>>(&stmt)) {
                for (auto& val : (*data)->values) {
                    data_values.push_back(val);
                    data_lines.push_back(line.line_number);
                }
            }
        };
        declarations(line.statements, collect);
    }
    data_ptr = 0;
}

Value Runtime::read_data() {
    if (data_ptr >= data_values.size()) {
        throw RuntimeError(ErrorCode::OUT_OF_DATA, "Out of DATA");
    }
    return data_values[data_ptr++];
}

void Runtime::restore_data(std::optional<int> line) {
    if (line && !data_line_map.count(*line)) fail(ErrorCode::UNDEFINED_LINE);
    data_ptr = line ? data_line_map.at(*line) : 0;
}

// ============================================================================
// Helpers
// ============================================================================

VarType Runtime::resolve_type(const std::string& name) const {
    if (!name.empty()) {
        char last = name.back();
        switch (last) {
            case '%': return VarType::INTEGER;
            case '!': return VarType::SINGLE;
            case '#': return VarType::DOUBLE;
            case '$': return VarType::STRING;
        }
    }

    if (!name.empty() && std::isalpha(name[0])) {
        char first = std::tolower(name[0]);
        auto it = def_type_map.find(first);
        if (it != def_type_map.end()) {
            return it->second;
        }
    }

    return VarType::SINGLE;
}

Value Runtime::default_for_type(VarType type) {
    switch (type) {
        case VarType::INTEGER: return int16_t{0};
        case VarType::SINGLE: return float{0.0f};
        case VarType::DOUBLE: return double{0.0};
        case VarType::STRING: return std::string{};
    }
    return float{0.0f};
}

} // namespace mbasic
