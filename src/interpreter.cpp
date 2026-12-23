#include "mbasic/interpreter.hpp"
#include "mbasic/program_io.hpp"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <limits>

namespace mbasic {

Interpreter::Interpreter(Runtime& runtime, IOHandler* io)
    : runtime_(runtime), io_(io)
{
    if (!io_) {
        io_owned_ = std::make_unique<ConsoleIO>();
        io_ = io_owned_.get();
    }
}

void Interpreter::run() {
    while (tick()) {
        // Continue execution
    }
}

bool Interpreter::tick() {
    // Check if halted
    if (!runtime_.pc.is_running()) {
        return false;
    }

    // Check for pause
    if (state_.pause_requested) {
        runtime_.pc.reason = StopReason::STOP;
        return false;
    }

    // Check for break
    if (runtime_.break_requested) {
        runtime_.break_requested = false;
        runtime_.pc.reason = StopReason::BREAK;
        return false;
    }

    // Check for breakpoint
    if (runtime_.breakpoints.count(runtime_.pc) && !state_.skip_next_breakpoint) {
        runtime_.pc.reason = StopReason::BREAKPOINT;
        state_.skip_next_breakpoint = true;
        return false;
    }
    state_.skip_next_breakpoint = false;

    // Get current statement
    Stmt* stmt = runtime_.statements.get(runtime_.pc);
    if (!stmt) {
        runtime_.pc = PC::halted();
        return false;
    }

    if (runtime_.trace_on && runtime_.pc.line >= 0 && runtime_.pc.stmt == 0)
        io_->print("[" + std::to_string(runtime_.pc.line) + "]");

    try {
        execute(*stmt);
        ++state_.statements_executed;
        PC last = runtime_.pc;
        advance_pc();
        if (last.is_running() && runtime_.pc.reason == StopReason::END && runtime_.error_pc)
            fail(ErrorCode::NO_RESUME, last.line);
    } catch (const RuntimeError& e) {
        return handle_error(e);
    } catch (const std::bad_alloc&) {
        return handle_error(RuntimeError(ErrorCode::OUT_OF_MEMORY, "Out of memory"));
    }
    return runtime_.pc.is_running();
}

bool Interpreter::handle_error(const RuntimeError& error) {
    PC failed = runtime_.pc;
    failed.reason = StopReason::RUNNING;
    PC origin = failed;
    if (error.line >= 0) origin.line = error.line;
    runtime_.next_pc.reset();
    runtime_.last_error_code = error.error_code;
    runtime_.last_error_line = std::max(0, origin.line);
    if (runtime_.error_handler_line && !runtime_.error_pc && !runtime_.direct_mode) {
        runtime_.error_pc = failed;
        if (runtime_.error_handler_is_gosub)
            runtime_.exec_stack.push_back({StackEntry::Type::GOSUB, runtime_.statements.next(failed), {}});
        runtime_.pc = runtime_.statements.find_line(*runtime_.error_handler_line);
        return true;
    }
    state_.error = {error.error_code, origin, error_message(error.error_code)};
    runtime_.pc.reason = StopReason::ERROR;
    return false;
}

void Interpreter::advance_pc() {
    if (runtime_.next_pc) {
        runtime_.pc = *runtime_.next_pc;
        runtime_.next_pc = std::nullopt;
    } else if (runtime_.pc.is_running()) {
        runtime_.pc = runtime_.statements.next(runtime_.pc);
    }
}

void Interpreter::jump_to(int line) {
    PC target = runtime_.statements.find_line(line);
    if (!runtime_.statements.valid(target)) {
        raise_error(ErrorCode::UNDEFINED_LINE, "Undefined line number: " + std::to_string(line));
    }
    runtime_.next_pc = target;
}

void Interpreter::stop() {
    runtime_.pc = PC::halted();
}

void Interpreter::raise_error(int code, const std::string& msg) {
    throw RuntimeError(code, msg, runtime_.pc.line);
}

// ============================================================================
// Statement Execution
// ============================================================================

void Interpreter::execute(Stmt& stmt) {
    std::visit([this](auto& s) {
        using T = std::decay_t<decltype(s)>;
        if constexpr (std::is_same_v<T, std::unique_ptr<PrintStmt>>) exec_print(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<PrintUsingStmt>>) exec_print_using(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<LprintStmt>>) exec_print(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<LprintUsingStmt>>) exec_print_using(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<InputStmt>>) exec_input(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<LineInputStmt>>) exec_line_input(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<LetStmt>>) exec_let(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<IfStmt>>) exec_if(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ForStmt>>) exec_for(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<NextStmt>>) exec_next(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<WhileStmt>>) exec_while(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<WendStmt>>) exec_wend(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<GotoStmt>>) exec_goto(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<GosubStmt>>) exec_gosub(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ReturnStmt>>) exec_return(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<OnGotoStmt>>) exec_on_goto(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<OnGosubStmt>>) exec_on_gosub(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<DataStmt>>) exec_data(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ReadStmt>>) exec_read(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<RestoreStmt>>) exec_restore(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<DimStmt>>) exec_dim(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<DefFnStmt>>) exec_def_fn(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<DefTypeStmt>>) exec_def_type(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<EndStmt>>) exec_end(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ClsStmt>>) exec_cls(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<StopStmt>>) exec_stop(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<RemStmt>>) exec_rem(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<SwapStmt>>) exec_swap(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<EraseStmt>>) exec_erase(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ClearStmt>>) exec_clear(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<OptionBaseStmt>>) exec_option_base(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<RandomizeStmt>>) exec_randomize(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<TronStmt>>) exec_tron(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<TroffStmt>>) exec_troff(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<NullStmt>>) {
            // The host terminal needs no delay at the end of a line.
            byte_value(eval(s->count));
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<WidthStmt>>) exec_width(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<PokeStmt>>) exec_poke(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ErrorStmt>>) exec_error(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<OnErrorStmt>>) exec_on_error(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ResumeStmt>>) exec_resume(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<OpenStmt>>) exec_open(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<CloseStmt>>) exec_close(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<FieldStmt>>) exec_field(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<GetStmt>>) exec_get(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<PutStmt>>) exec_put(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<LsetStmt>>) exec_lset(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<RsetStmt>>) exec_rset(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<WriteStmt>>) exec_write(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<ChainStmt>>) exec_chain(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<CommonStmt>>) exec_common(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<MidAssignStmt>>) exec_mid_assign(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<CallStmt>>) exec_call(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<OutStmt>>) exec_out(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<WaitStmt>>) exec_wait(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<KillStmt>>) exec_kill(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<NameStmt>>) exec_name(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<MergeStmt>>) exec_merge(*s);
        else if constexpr (std::is_same_v<T, std::unique_ptr<DeleteStmt>>) {
            state_.delete_request = s->range;
            runtime_.pc.reason = StopReason::END;
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<RunStmt>>) exec_run(*s);
    }, stmt);
}

void Interpreter::exec_let(LetStmt& s) {
    Value val = eval(s.expression);
    set_lvalue(s.target, val);
}

void Interpreter::exec_if(IfStmt& s) {
    bool condition = to_bool(eval(s.condition));
    auto line = condition ? s.then_line : s.else_line;
    int slot = condition ? s.then_slot : s.else_slot;
    if (line) jump_to(*line);
    else if (slot >= 0) runtime_.next_pc = PC::running_at(runtime_.pc.line, slot);
}

void Interpreter::exec_for(ForStmt& s) {
    auto variable = runtime_.key(s.variable.name);
    auto type = runtime_.resolve_type(variable);
    if (type != VarType::INTEGER && type != VarType::SINGLE) fail(ErrorCode::TYPE_MISMATCH);
    runtime_.set_variable(variable, eval(s.start_expr));
    double start = to_number(runtime_.get_variable(variable));
    double limit = to_number(coerce_to(eval(s.end_expr), type));
    double step = s.step_expr ? to_number(coerce_to(eval(*s.step_expr), type)) : 1;

    auto& stack = runtime_.for_states;
    auto old = std::find_if(stack.begin(), stack.end(),
        [&](const auto& loop) { return loop.variable == variable; });
    stack.erase(old, stack.end());
    if (step < 0 ? start >= limit : start <= limit) {
        stack.push_back({variable, runtime_.statements.next(runtime_.pc), limit, step});
        return;
    }

    PC scan = runtime_.pc;
    int depth = 1;
    while (depth) {
        scan = runtime_.statements.next(scan);
        if (!runtime_.statements.valid(scan)) fail(ErrorCode::FOR_WITHOUT_NEXT);
        const auto& stmt = *runtime_.statements.get(scan);
        if (std::holds_alternative<std::unique_ptr<ForStmt>>(stmt)) ++depth;
        if (std::holds_alternative<std::unique_ptr<NextStmt>>(stmt)) --depth;
    }
    runtime_.next_pc = runtime_.statements.next(scan);
}

void Interpreter::exec_next(NextStmt& s) {
    auto& stack = runtime_.for_states;
    if (!s.variables.empty()) {
        auto name = runtime_.key(s.variables.front().name);
        while (!stack.empty() && stack.back().variable != name) stack.pop_back();
    }
    if (stack.empty()) fail(ErrorCode::NEXT_WITHOUT_FOR);
    auto& loop = stack.back();
    double n = to_number(runtime_.get_variable(loop.variable)) + loop.step_value;
    runtime_.set_variable(loop.variable, n);
    n = to_number(runtime_.get_variable(loop.variable));
    if (loop.step_value < 0 ? n < loop.end_value : n > loop.end_value) stack.pop_back();
    else runtime_.next_pc = loop.resume_pc;
}

void Interpreter::exec_while(WhileStmt& s) {
    Value cond = eval(s.condition);

    if (to_bool(cond)) {
        // Push WHILE marker
        StackEntry entry;
        entry.type = StackEntry::Type::WHILE;
        entry.loop_pc = runtime_.pc;
        runtime_.exec_stack.push_back(entry);
    } else {
        // Skip to WEND
        // For now, we need to scan forward to find WEND
        // This is a simplified approach - proper implementation would track nesting
        PC scan = runtime_.pc;
        int depth = 1;
        while (depth > 0) {
            scan = runtime_.statements.next(scan);
            if (!runtime_.statements.valid(scan)) {
                raise_error(ErrorCode::WHILE_WITHOUT_WEND, "WHILE without WEND");
            }
            Stmt* stmt = runtime_.statements.get(scan);
            if (std::get_if<std::unique_ptr<WhileStmt>>(stmt)) {
                depth++;
            } else if (std::get_if<std::unique_ptr<WendStmt>>(stmt)) {
                depth--;
            }
        }
        runtime_.next_pc = runtime_.statements.next(scan);
    }
}

void Interpreter::exec_wend([[maybe_unused]] WendStmt& s) {
    // Find matching WHILE on stack
    for (auto it = runtime_.exec_stack.rbegin(); it != runtime_.exec_stack.rend(); ++it) {
        if (it->type == StackEntry::Type::WHILE) {
            // Jump back to WHILE to re-check condition
            runtime_.next_pc = it->loop_pc;
            runtime_.exec_stack.erase(std::next(it).base());
            return;
        }
    }

    raise_error(ErrorCode::WEND_WITHOUT_WHILE, "WEND without WHILE");
}

void Interpreter::exec_goto(GotoStmt& s) {
    jump_to(s.target_line);
}

void Interpreter::exec_gosub(GosubStmt& s) {
    StackEntry entry;
    entry.type = StackEntry::Type::GOSUB;
    entry.return_pc = runtime_.statements.next(runtime_.pc);
    runtime_.exec_stack.push_back(entry);

    jump_to(s.target_line);
}

void Interpreter::exec_return(ReturnStmt& s) {
    // Find GOSUB on stack
    for (auto it = runtime_.exec_stack.rbegin(); it != runtime_.exec_stack.rend(); ++it) {
        if (it->type == StackEntry::Type::GOSUB) {
            if (s.target_line) {
                runtime_.next_pc = runtime_.statements.find_line(*s.target_line);
            } else {
                runtime_.next_pc = it->return_pc;
            }
            runtime_.exec_stack.erase(std::next(it).base());
            return;
        }
    }

    raise_error(ErrorCode::RETURN_WITHOUT_GOSUB, "RETURN without GOSUB");
}

void Interpreter::exec_on_goto(OnGotoStmt& s) {
    int idx = byte_value(eval(s.selector));
    if (idx >= 1 && idx <= static_cast<int>(s.targets.size())) {
        jump_to(s.targets[idx - 1]);
    }
    // If out of range, continue to next statement
}

void Interpreter::exec_on_gosub(OnGosubStmt& s) {
    int idx = byte_value(eval(s.selector));
    if (idx >= 1 && idx <= static_cast<int>(s.targets.size())) {
        StackEntry entry;
        entry.type = StackEntry::Type::GOSUB;
        entry.return_pc = runtime_.statements.next(runtime_.pc);
        runtime_.exec_stack.push_back(entry);
        jump_to(s.targets[idx - 1]);
    }
}

void Interpreter::exec_data([[maybe_unused]] DataStmt& s) {
    // DATA is not allowed in direct mode
    if (runtime_.direct_mode) {
        raise_error(ErrorCode::ILLEGAL_DIRECT, "Illegal direct");
    }
    // DATA statements are processed at load time
}

void Interpreter::exec_read(ReadStmt& s) {
    for (const auto& var : s.variables) {
        Value val = runtime_.read_data();
        auto type = std::visit([&](const auto& v) { return runtime_.resolve_type(v.name); }, var);
        if (type != VarType::STRING && is_string(val)) {
            try {
                val = input_number(string_value(val), type);
            } catch (const RuntimeError& error) {
                fail(error.error_code, runtime_.data_lines.at(runtime_.data_ptr-1));
            }
        }
        set_lvalue(var, val);
    }
}

void Interpreter::exec_restore(RestoreStmt& s) {
    runtime_.restore_data(s.target_line);
}

void Interpreter::exec_dim(DimStmt& s) {
    for (const auto& decl : s.arrays) {
        std::vector<int> dims;
        for (const auto& dim_expr : decl.dimensions) {
            dims.push_back(to_integer(eval(dim_expr)));
        }
        runtime_.dim_array(decl.name, dims, runtime_.resolve_type(decl.name));
    }
}

void Interpreter::exec_def_fn([[maybe_unused]] DefFnStmt& s) {
    // DEF FN is not allowed in direct mode
    if (runtime_.direct_mode) {
        raise_error(ErrorCode::ILLEGAL_DIRECT, "Illegal direct");
    }
    runtime_.user_functions[runtime_.key(s.name.substr(2))] = &s;
}

void Interpreter::exec_def_type(DefTypeStmt& s) {
    for (auto [first,last] : s.ranges) {
        if (first > last) fail(ErrorCode::SYNTAX_ERROR);
        for (char c = first; c <= last; ++c) runtime_.def_type_map[c] = s.type;
    }
}

void Interpreter::exec_end(EndStmt& s) {
    runtime_.close_files();
    runtime_.error_pc.reset();
    runtime_.system_exit = s.system;
    runtime_.pc.reason = StopReason::END;
}

void Interpreter::exec_cls([[maybe_unused]] ClsStmt& s) {
    // Clear screen using ANSI escape sequence
    io_->print("\033[2J\033[H");
}

void Interpreter::exec_stop([[maybe_unused]] StopStmt& s) {
    runtime_.pc.reason = StopReason::STOP;
}

void Interpreter::exec_rem([[maybe_unused]] RemStmt& s) {
    // Comments - nothing to do
}

void Interpreter::exec_swap(SwapStmt& s) {
    Value v1 = get_lvalue(s.var1);
    Value v2 = get_lvalue(s.var2);
    if (get_type(v1) != get_type(v2)) fail(ErrorCode::TYPE_MISMATCH);
    set_lvalue(s.var1, v2);
    set_lvalue(s.var2, v1);
}

void Interpreter::exec_erase(EraseStmt& s) {
    for (const auto& name : s.arrays) {
        runtime_.erase_array(name);
    }
}

void Interpreter::exec_clear([[maybe_unused]] ClearStmt& s) {
    PC current = runtime_.pc;
    runtime_.reset();
    runtime_.pc = current;
    runtime_.cleared = true;
}

void Interpreter::exec_option_base(OptionBaseStmt& s) {
    if (runtime_.base_declared || runtime_.has_arrays()) fail(ErrorCode::DUPLICATE_DEFINITION);
    runtime_.base_declared = true;
    runtime_.array_base = s.base;
}

void Interpreter::exec_randomize(RandomizeStmt& s) {
    if (s.seed) {
        runtime_.random.randomize(to_integer(eval(*s.seed)));
        return;
    }
    for (;;) {
        auto text = io_->input("Random number seed (-32768 to 32767)? ");
        try {
            runtime_.random.randomize(to_integer(input_number(text)));
            return;
        } catch (const RuntimeError& error) {
            if (error.error_code != ErrorCode::SYNTAX_ERROR) throw;
        }
    }
}

void Interpreter::exec_tron([[maybe_unused]] TronStmt& s) {
    runtime_.trace_on = true;
}

void Interpreter::exec_troff([[maybe_unused]] TroffStmt& s) {
    runtime_.trace_on = false;
}

void Interpreter::exec_width(WidthStmt& s) {
    io_->set_width(checked_number(eval(s.width), 1, 255));
}

void Interpreter::exec_poke([[maybe_unused]] PokeStmt& s) {
    // POKE is not supported in this implementation
}

void Interpreter::exec_error(ErrorStmt& s) {
    int code = checked_number(eval(s.error_code), 1, 255);
    raise_error(code, error_message(code));
}

void Interpreter::exec_on_error(OnErrorStmt& s) {
    if (s.target_line && !runtime_.statements.find_line(*s.target_line).is_running())
        fail(ErrorCode::UNDEFINED_LINE);
    if (!s.target_line && runtime_.error_pc)
        fail(runtime_.last_error_code, runtime_.last_error_line);
    runtime_.error_handler_line = s.target_line;
    runtime_.error_handler_is_gosub = s.is_gosub;
}

void Interpreter::exec_resume(ResumeStmt& s) {

    if (!runtime_.error_pc) {
        raise_error(ErrorCode::RESUME_WITHOUT_ERROR, "RESUME without error");
    }

    if (s.resume_type == ResumeStmt::Type::NEXT) {
        // Continue to next statement after the one that caused the error
        runtime_.next_pc = runtime_.statements.next(*runtime_.error_pc);
    } else if (s.target_line && *s.target_line != 0) {
        // RESUME line_number - go to specific line
        jump_to(*s.target_line);
    } else {
        // RESUME (implicit) - retry the statement that caused the error
        runtime_.next_pc = runtime_.statements.retry(*runtime_.error_pc);
    }

    runtime_.last_error_code = 0;
    runtime_.error_pc = std::nullopt;
}

void Interpreter::exec_chain(ChainStmt& s) {
    // CHAIN - load and run another program
    InterpreterState::ChainRequest req;
    req.filename = string_value(eval(s.filename));
    if (s.line_number) {
        req.line_number = checked_number(eval(*s.line_number), 0, 65529);
    }
    req.all = s.all;
    req.merge = s.merge;
    req.deletion = s.deletion;

    // Set the chain request - the REPL will handle it
    state_.chain_request = req;

    // Stop execution - REPL will load new program and continue
    runtime_.pc.reason = StopReason::END;
}

void Interpreter::exec_common(CommonStmt&) {
    // CHAIN scans the entire source for COMMON declarations.
}

void Interpreter::exec_mid_assign(MidAssignStmt& s) {
    auto current = string_value(runtime_.get_variable(s.variable.name));
    size_t start = checked_number(eval(s.start), 1, current.size()) - 1;
    size_t length = s.length ? byte_value(eval(*s.length)) : 255;
    auto replacement = string_value(eval(s.replacement));
    length = std::min({length, current.size()-start, replacement.size()});
    current.replace(start, length, replacement, 0, length);
    runtime_.set_field(s.variable.name, current);
}

void Interpreter::exec_call([[maybe_unused]] CallStmt& s) {
    // CALL - not implemented
}

void Interpreter::exec_out([[maybe_unused]] OutStmt& s) {
    // OUT - hardware I/O, not implemented
}

void Interpreter::exec_wait([[maybe_unused]] WaitStmt& s) {
    // WAIT - hardware I/O, not implemented
}

void Interpreter::exec_kill(KillStmt& s) {
    // KILL - delete a file
    std::string filename = string_value(eval(s.filename));
    if (filename.empty() || filename.find('\0') != std::string::npos) fail(ErrorCode::BAD_FILE_NAME);
    if (std::remove(filename.c_str()) != 0) {
        raise_error(ErrorCode::FILE_NOT_FOUND, "Cannot delete file: " + filename);
    }
}

void Interpreter::exec_name(NameStmt& s) {
    auto from = string_value(eval(s.old_name));
    auto to = string_value(eval(s.new_name));
    rename_file(from, to);
}

void Interpreter::exec_merge(MergeStmt& s) {
    state_.run_request = {string_value(eval(s.filename)), {}, true, true};
    runtime_.pc.reason = StopReason::END;
}

void Interpreter::exec_run(RunStmt& s) {
    if (s.filename) {
        state_.run_request = {string_value(eval(*s.filename)), s.start_line, s.load_only, false};
        runtime_.pc.reason = StopReason::END;
    } else {
        auto origin = runtime_.pc;
        runtime_.reset();
        runtime_.pc = origin;
        runtime_.direct_mode = false;
        if (s.start_line) jump_to(*s.start_line);
        else runtime_.next_pc = runtime_.statements.first();
    }
}

// ============================================================================
// LValue helpers
// ============================================================================

Value Interpreter::get_lvalue(const std::variant<VariableExpr, ArrayAccessExpr>& lv) {
    return std::visit([this](const auto& v) -> Value {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, VariableExpr>) {
            return runtime_.get_variable(v.name);
        } else {
            std::vector<int> indices;
            for (const auto& idx : v.indices) {
                indices.push_back(to_integer(eval(idx)));
            }
            return runtime_.get_array(v.name, indices);
        }
    }, lv);
}

void Interpreter::set_lvalue(const std::variant<VariableExpr, ArrayAccessExpr>& lv, const Value& val) {
    std::visit([this, &val](const auto& v) {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, VariableExpr>) {
            runtime_.set_variable(v.name, val);
        } else {
            std::vector<int> indices;
            for (const auto& idx : v.indices) {
                indices.push_back(to_integer(eval(idx)));
            }
            runtime_.set_array(v.name, indices, val);
        }
    }, lv);
}

// ============================================================================
// Expression Evaluation
// ============================================================================

Value Interpreter::eval(const Expr& expr) {
    return std::visit([this](const auto& e) -> Value {
        using T = std::decay_t<decltype(e)>;
        if constexpr (std::is_same_v<T, std::unique_ptr<NumberExpr>>) {
            return e->value;
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<StringExpr>>) {
            return e->value;
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<VariableExpr>>) {
            return runtime_.get_variable(e->name);
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<BinaryExpr>>) {
            return eval_binary(*e);
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<UnaryExpr>>) {
            return eval_unary(*e);
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<FunctionCallExpr>>) {
            return eval_function(*e);
        }
        else if constexpr (std::is_same_v<T, std::unique_ptr<ArrayAccessExpr>>) {
            std::vector<int> indices;
            for (const auto& idx : e->indices) {
                indices.push_back(to_integer(eval(idx)));
            }
            return runtime_.get_array(e->name, indices);
        }
        else {
            return 0.0;
        }
    }, expr);
}

Value Interpreter::eval_binary(const BinaryExpr& e) {
    using T = TokenType;
    Value left = eval(e.left);
    Value right = eval(e.right);
    if (is_string(left) != is_string(right)) fail(ErrorCode::TYPE_MISMATCH);
    int cmp;
    if (is_string(left)) {
        const auto& a = string_value(left);
        const auto& b = string_value(right);
        if (e.op == T::PLUS) return coerce_to(a+b, VarType::STRING);
        cmp = a.compare(b);
    } else {
        double a = to_number(left), b = to_number(right);
        cmp = (a > b) - (a < b);
    }

    auto truth = [](bool condition) { return static_cast<int16_t>(condition ? -1 : 0); };
    switch (e.op) {
        case T::EQUAL: return truth(cmp == 0);
        case T::NOT_EQUAL: return truth(cmp != 0);
        case T::LESS_THAN: return truth(cmp < 0);
        case T::GREATER_THAN: return truth(cmp > 0);
        case T::LESS_EQUAL: return truth(cmp <= 0);
        case T::GREATER_EQUAL: return truth(cmp >= 0);
        case T::REL_ANY: return truth(true);
        default: break;
    }

    double a = to_number(left), b = to_number(right);
    auto type = std::max(get_type(left), get_type(right));
    double result;
    switch (e.op) {
        case T::PLUS: result = a+b; break;
        case T::MINUS: result = a-b; break;
        case T::MULTIPLY: result = a*b; break;
        case T::DIVIDE:
        case T::POWER:
            if (type == VarType::INTEGER) type = VarType::SINGLE;
            if ((e.op == T::DIVIDE && b == 0) || (e.op == T::POWER && a == 0 && b < 0)) {
                if (runtime_.error_handler_line) fail(ErrorCode::DIVISION_BY_ZERO);
                io_->print("Division by zero\n");
                result = std::copysign(std::numeric_limits<float>::max()/2, a);
            } else {
                result = e.op == T::DIVIDE ? a/b : std::pow(a,b);
                if (std::isnan(result)) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
            }
            break;
        default: {
            int x = to_integer(left), y = to_integer(right);
            if (!y && (e.op == T::MOD || e.op == T::BACKSLASH)) fail(ErrorCode::DIVISION_BY_ZERO);
            switch (e.op) {
                case T::MOD: return static_cast<int16_t>(x % y);
                case T::BACKSLASH: return to_integer(double(x / y));
                case T::AND: return static_cast<int16_t>(x & y);
                case T::OR: return static_cast<int16_t>(x | y);
                case T::XOR: return static_cast<int16_t>(x ^ y);
                case T::EQV: return static_cast<int16_t>(~(x ^ y));
                case T::IMP: return static_cast<int16_t>(~x | y);
                default: fail(ErrorCode::INTERNAL_ERROR);
            }
        }
    }
    if (type == VarType::INTEGER && (result < -32768 || result > 32767)) type = VarType::SINGLE;
    return coerce_to(result, type);
}

Value Interpreter::eval_unary(const UnaryExpr& e) {
    auto value = eval(e.operand);
    if (e.op == TokenType::NOT) return static_cast<int16_t>(~to_integer(value));
    auto n = to_number(value);
    if (e.op == TokenType::PLUS) return value;
    if (n == -32768 && get_type(value) == VarType::INTEGER) return 32768.0f;
    return coerce_to(-n, get_type(value));
}

Value Interpreter::eval_function(const FunctionCallExpr& e) {
    // Evaluate arguments
    std::vector<Value> args;
    for (const auto& arg : e.args) {
        args.push_back(eval(arg));
    }

    // Check for user-defined function
    if (e.name.substr(0, 2) == "fn") {
        return eval_user_function(e.name, args);
    }

    // Built-in functions
    const std::string& name = e.name;

    size_t low = 1, high = 1;
    if (name == "inkey$" || name == "date$" || name == "time$" || name == "timer") low = high = 0;
    if (name == "rnd" || name == "error$") low = 0;
    if (name == "left$" || name == "right$" || name == "string$") low = high = 2;
    if (name == "mid$" || name == "instr") { low = 2; high = 3; }
    if (name == "input$") high = 2;
    if (args.size() < low || args.size() > high) fail(ErrorCode::SYNTAX_ERROR);

    if (name == "abs") return builtin_abs(args);
    if (name == "atn") return builtin_atn(args);
    if (name == "cos") return builtin_cos(args);
    if (name == "exp") return builtin_exp(args);
    if (name == "fix") return builtin_fix(args);
    if (name == "int") return builtin_int(args);
    if (name == "log") return builtin_log(args);
    if (name == "rnd") return builtin_rnd(args);
    if (name == "sgn") return builtin_sgn(args);
    if (name == "sin") return builtin_sin(args);
    if (name == "sqr") return builtin_sqr(args);
    if (name == "tan") return builtin_tan(args);
    if (name == "cint") return builtin_cint(args);
    if (name == "csng") return builtin_csng(args);
    if (name == "cdbl") return builtin_cdbl(args);
    if (name == "asc") return builtin_asc(args);
    if (name == "chr$") return builtin_chr(args);
    if (name == "hex$") return builtin_hex(args);
    if (name == "oct$") return builtin_oct(args);
    if (name == "left$") return builtin_left(args);
    if (name == "right$") return builtin_right(args);
    if (name == "mid$") return builtin_mid(args);
    if (name == "len") return builtin_len(args);
    if (name == "str$") return builtin_str(args);
    if (name == "val") return builtin_val(args);
    if (name == "space$") return builtin_space(args);
    if (name == "string$") return builtin_string(args);
    if (name == "instr") return builtin_instr(args);
    if (name == "fre") return builtin_fre(args);
    if (name == "pos") return builtin_pos(args);
    if (name == "peek") return builtin_peek(args);
    if (name == "inp") return builtin_inp(args);
    if (name == "eof") return builtin_eof(args);
    if (name == "lof") return builtin_lof(args);
    if (name == "loc") return builtin_loc(args);
    if (name == "cvi") return builtin_cvi(args);
    if (name == "cvs") return builtin_cvs(args);
    if (name == "cvd") return builtin_cvd(args);
    if (name == "mki$") return builtin_mki(args);
    if (name == "mks$") return builtin_mks(args);
    if (name == "mkd$") return builtin_mkd(args);
    if (name == "inkey$") return builtin_inkey(args);
    if (name == "input$") return builtin_input_func(args);
    if (name == "lpos") return builtin_lpos(args);
    if (name == "erl") return builtin_erl(args);
    if (name == "err") return builtin_err(args);
    if (name == "timer") return builtin_timer(args);
    if (name == "date$") return builtin_date(args);
    if (name == "time$") return builtin_time(args);
    if (name == "environ$") return builtin_environ(args);
    if (name == "error$") return builtin_error_str(args);

    raise_error(ErrorCode::UNDEFINED_USER_FUNCTION, "Unknown function: " + name);
    return 0.0;
}

Value Interpreter::eval_user_function(const std::string& name, const std::vector<Value>& args) {
    auto key = runtime_.key(name.substr(2));
    auto it = runtime_.user_functions.find(key);
    if (it == runtime_.user_functions.end()) fail(ErrorCode::UNDEFINED_USER_FUNCTION);
    const auto& fn = *it->second;
    if (args.size() != fn.params.size()) fail(ErrorCode::SYNTAX_ERROR);
    if (call_depth_ >= 128) fail(ErrorCode::OUT_OF_MEMORY);

    // A function can fail while it converts an argument or evaluates its body.
    struct Scope {
        Runtime& runtime;
        decltype(Runtime::locals) saved;
        int& depth;
        ~Scope() { runtime.locals = std::move(saved); --depth; }
    } scope{runtime_, std::move(runtime_.locals), call_depth_};
    ++call_depth_;
    runtime_.locals.clear();
    for (size_t i = 0; i < args.size(); ++i) {
        auto id = runtime_.key(fn.params[i]);
        runtime_.locals[id] = coerce_to(args[i], runtime_.resolve_type(id));
    }
    return coerce_to(eval(fn.body), runtime_.resolve_type(key));
}

// Built-in functions

Value Interpreter::builtin_abs(const std::vector<Value>& args) {
    double n = std::abs(to_number(args[0]));
    if (n == 32768 && get_type(args[0]) == VarType::INTEGER) return 32768.0f;
    return coerce_to(n, get_type(args[0]));
}

Value Interpreter::builtin_atn(const std::vector<Value>& args) {
    return static_cast<float>(std::atan(to_number(args[0])));
}

Value Interpreter::builtin_cos(const std::vector<Value>& args) {
    return static_cast<float>(std::cos(to_number(args[0])));
}

Value Interpreter::builtin_exp(const std::vector<Value>& args) {
    return coerce_to(std::exp(to_number(args[0])), VarType::SINGLE);
}

Value Interpreter::builtin_fix(const std::vector<Value>& args) {
    return coerce_to(std::trunc(to_number(args[0])), get_type(args[0]));
}

Value Interpreter::builtin_int(const std::vector<Value>& args) {
    return coerce_to(std::floor(to_number(args[0])), get_type(args[0]));
}

Value Interpreter::builtin_log(const std::vector<Value>& args) {
    return log_521(to_number(args[0]));
}

Value Interpreter::builtin_rnd(const std::vector<Value>& args) {
    return runtime_.random.next(args.empty() ? 1 : to_number(args[0]));
}

Value Interpreter::builtin_sgn(const std::vector<Value>& args) {
    double val = to_number(args[0]);
    return static_cast<int16_t>((val > 0) - (val < 0));
}

Value Interpreter::builtin_sin(const std::vector<Value>& args) {
    return static_cast<float>(std::sin(to_number(args[0])));
}

Value Interpreter::builtin_sqr(const std::vector<Value>& args) {
    auto n = to_number(args[0]);
    if (n < 0) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    return static_cast<float>(std::sqrt(n));
}

Value Interpreter::builtin_tan(const std::vector<Value>& args) {
    return static_cast<float>(std::tan(to_number(args[0])));
}

Value Interpreter::builtin_cint(const std::vector<Value>& args) {
    return to_integer(args[0]);
}

Value Interpreter::builtin_csng(const std::vector<Value>& args) {
    return coerce_to(args[0], VarType::SINGLE);
}

Value Interpreter::builtin_cdbl(const std::vector<Value>& args) {
    return to_number(args[0]);
}

Value Interpreter::builtin_asc(const std::vector<Value>& args) {
    const auto& text = string_value(args[0]);
    if (text.empty()) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    return static_cast<int16_t>(static_cast<unsigned char>(text.front()));
}

Value Interpreter::builtin_chr(const std::vector<Value>& args) {
    return std::string(1, static_cast<char>(byte_value(args[0])));
}

Value Interpreter::builtin_hex(const std::vector<Value>& args) {
    std::ostringstream out;
    out << std::hex << std::uppercase << static_cast<uint16_t>(checked_number(args[0], -32768, 65535, ErrorCode::OVERFLOW_ERROR));
    return out.str();
}

Value Interpreter::builtin_oct(const std::vector<Value>& args) {
    std::ostringstream out;
    out << std::oct << static_cast<uint16_t>(checked_number(args[0], -32768, 65535, ErrorCode::OVERFLOW_ERROR));
    return out.str();
}

Value Interpreter::builtin_left(const std::vector<Value>& args) {
    return string_value(args[0]).substr(0, byte_value(args[1]));
}

Value Interpreter::builtin_right(const std::vector<Value>& args) {
    const auto& text = string_value(args[0]);
    size_t count = byte_value(args[1]);
    return text.substr(text.size() - std::min(count, text.size()));
}

Value Interpreter::builtin_mid(const std::vector<Value>& args) {
    const auto& text = string_value(args[0]);
    size_t start = checked_number(args[1], 1, 255)-1;
    return text.substr(std::min(start, text.size()), args.size() == 3 ? byte_value(args[2]) : 255);
}

Value Interpreter::builtin_len(const std::vector<Value>& args) {
    return static_cast<int16_t>(string_value(args[0]).size());
}

Value Interpreter::builtin_str(const std::vector<Value>& args) {
    return (to_number(args[0]) < 0 ? "" : " ") + number_text(args[0]);
}

Value Interpreter::builtin_val(const std::vector<Value>& args) {
    return input_number(string_value(args[0]), VarType::DOUBLE, true);
}

Value Interpreter::builtin_space(const std::vector<Value>& args) {
    return std::string(byte_value(args[0]), ' ');
}

Value Interpreter::builtin_string(const std::vector<Value>& args) {
    int count = byte_value(args[0]);
    int c = is_string(args[1]) ? to_integer(builtin_asc({args[1]})) : byte_value(args[1]);
    return std::string(count, static_cast<char>(c));
}

Value Interpreter::builtin_instr(const std::vector<Value>& args) {
    size_t start = args.size() == 3 ? checked_number(args[0], 1, 255)-1 : 0;
    const auto& text = string_value(args[args.size()-2]);
    const auto& pattern = string_value(args.back());
    auto found = text.find(pattern, start);
    return static_cast<int16_t>(found == std::string::npos || start >= text.size() ? 0 : found+1);
}

Value Interpreter::builtin_fre([[maybe_unused]] const std::vector<Value>& args) {
    // Return a large number indicating "lots of free memory"
    return 32767.0;
}

Value Interpreter::builtin_pos([[maybe_unused]] const std::vector<Value>& args) {
    return static_cast<double>(io_->get_column() + 1);  // 1-based
}

Value Interpreter::builtin_peek([[maybe_unused]] const std::vector<Value>& args) {
    // PEEK not implemented - return 0
    return 0.0;
}

Value Interpreter::builtin_inp([[maybe_unused]] const std::vector<Value>& args) {
    // INP not implemented - return 0
    return 0.0;
}

Value Interpreter::builtin_cvi(const std::vector<Value>& args) {
    // Convert 2-byte string to integer
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "CVI requires argument");
    std::string s = string_value(args[0]);
    if (s.size() < 2) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    int16_t val;
    std::memcpy(&val, s.data(), sizeof(int16_t));
    return val;
}

Value Interpreter::builtin_cvs(const std::vector<Value>& args) {
    // Convert 4-byte string to single precision float
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "CVS requires argument");
    std::string s = string_value(args[0]);
    if (s.size() < 4) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    float val;
    std::memcpy(&val, s.data(), sizeof(float));
    return val;
}

Value Interpreter::builtin_cvd(const std::vector<Value>& args) {
    // Convert 8-byte string to double precision float
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "CVD requires argument");
    std::string s = string_value(args[0]);
    if (s.size() < 8) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    double val;
    std::memcpy(&val, s.data(), sizeof(double));
    return val;
}

Value Interpreter::builtin_mki(const std::vector<Value>& args) {
    // Convert integer to 2-byte string
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "MKI$ requires argument");
    int16_t val = to_integer(args[0]);
    std::string result(2, '\0');
    std::memcpy(&result[0], &val, sizeof(int16_t));
    return result;
}

Value Interpreter::builtin_mks(const std::vector<Value>& args) {
    // Convert single to 4-byte string
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "MKS$ requires argument");
    float val = static_cast<float>(to_number(args[0]));
    std::string result(4, '\0');
    std::memcpy(&result[0], &val, sizeof(float));
    return result;
}

Value Interpreter::builtin_mkd(const std::vector<Value>& args) {
    // Convert double to 8-byte string
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "MKD$ requires argument");
    double val = to_number(args[0]);
    std::string result(8, '\0');
    std::memcpy(&result[0], &val, sizeof(double));
    return result;
}

Value Interpreter::builtin_inkey([[maybe_unused]] const std::vector<Value>& args) {
    // Non-blocking keyboard input
    auto key = io_->inkey();
    if (key) {
        return std::string(1, *key);
    }
    return std::string{};
}

Value Interpreter::builtin_lpos([[maybe_unused]] const std::vector<Value>& args) {
    // Line printer position - just return 0 (no printer support)
    return 0.0;
}

Value Interpreter::builtin_erl([[maybe_unused]] const std::vector<Value>& args) {
    // ERL - return line number where last error occurred
    return static_cast<double>(runtime_.last_error_line);
}

Value Interpreter::builtin_err([[maybe_unused]] const std::vector<Value>& args) {
    // ERR - return last error code
    return static_cast<double>(runtime_.last_error_code);
}

Value Interpreter::builtin_timer([[maybe_unused]] const std::vector<Value>& args) {
    // TIMER - return seconds since midnight
    std::time_t now = std::time(nullptr);
    std::tm* tm = std::localtime(&now);
    return static_cast<double>(tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec);
}

Value Interpreter::builtin_date([[maybe_unused]] const std::vector<Value>& args) {
    // DATE$ - return current date as string MM-DD-YYYY
    std::time_t now = std::time(nullptr);
    std::tm* tm = std::localtime(&now);
    char buf[32];  // Extra space to avoid truncation warnings
    std::snprintf(buf, sizeof(buf), "%02d-%02d-%04d",
                  tm->tm_mon + 1, tm->tm_mday, tm->tm_year + 1900);
    return std::string(buf);
}

Value Interpreter::builtin_time([[maybe_unused]] const std::vector<Value>& args) {
    // TIME$ - return current time as string HH:MM:SS
    std::time_t now = std::time(nullptr);
    std::tm* tm = std::localtime(&now);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d",
                  tm->tm_hour, tm->tm_min, tm->tm_sec);
    return std::string(buf);
}

Value Interpreter::builtin_environ(const std::vector<Value>& args) {
    // ENVIRON$(name) - get environment variable
    if (args.empty()) raise_error(ErrorCode::ILLEGAL_FUNCTION_CALL, "ENVIRON$ requires argument");
    std::string name = string_value(args[0]);
    const char* val = std::getenv(name.c_str());
    return val ? std::string(val) : std::string{};
}

Value Interpreter::builtin_error_str(const std::vector<Value>& args) {
    // ERROR$(code) - return error message for error code
    int code;
    if (args.empty()) {
        code = runtime_.last_error_code;
    } else {
        code = byte_value(args[0]);
    }
    return error_message(code);
}

void Interpreter::provide_input(const std::string& input) {
    state_.input_buffer.push_back(input);
}

} // namespace mbasic
