#include "studio/core/Command.h"

#include <stdexcept>

namespace studio::core {

CommandHistory::CommandHistory(std::size_t limit) : limit_(limit) {
    if (limit_ == 0) {
        throw std::invalid_argument("CommandHistory limit must be at least 1");
    }
}

Result<void> CommandHistory::execute(std::unique_ptr<Command> command) {
    if (!command) {
        return Error{ErrorCode::InvalidArgument, "null command"};
    }
    if (auto r = command->apply(); !r.ok()) {
        return r;
    }

    // Applying a new command discards the redo branch.
    if (cleanIndex_ && *cleanIndex_ > index_) {
        cleanIndex_.reset();
    }
    commands_.resize(index_);
    commands_.push_back(std::move(command));
    ++index_;

    if (commands_.size() > limit_) {
        commands_.erase(commands_.begin());
        --index_;
        if (cleanIndex_) {
            if (*cleanIndex_ == 0) {
                cleanIndex_.reset();
            } else {
                --*cleanIndex_;
            }
        }
    }
    notify();
    return {};
}

bool CommandHistory::undo() {
    if (!canUndo()) {
        return false;
    }
    --index_;
    commands_[index_]->revert();
    notify();
    return true;
}

Result<void> CommandHistory::redo() {
    if (!canRedo()) {
        return Error{ErrorCode::InvalidArgument, "nothing to redo"};
    }
    if (auto r = commands_[index_]->apply(); !r.ok()) {
        return r;
    }
    ++index_;
    notify();
    return {};
}

std::string CommandHistory::undoLabel() const {
    return canUndo() ? commands_[index_ - 1]->label() : std::string{};
}

std::string CommandHistory::redoLabel() const {
    return canRedo() ? commands_[index_]->label() : std::string{};
}

void CommandHistory::markClean() {
    cleanIndex_ = index_;
    notify();
}

void CommandHistory::clear() {
    commands_.clear();
    index_ = 0;
    cleanIndex_ = 0;
    notify();
}

}  // namespace studio::core
