#pragma once

// Command-based undo/redo.
//
// Every document change goes through a Command. apply() performs it and must
// leave the document unchanged when it returns an error. revert() exactly
// undoes a successful apply() and must not fail. Commands hold only the data
// needed to apply/revert (IDs, values), never large media buffers.
//
// Not thread-safe: use from the thread that owns the document.

#include "studio/core/Result.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace studio::core {

class Command {
public:
    virtual ~Command() = default;
    [[nodiscard]] virtual std::string label() const = 0;
    [[nodiscard]] virtual Result<void> apply() = 0;
    virtual void revert() = 0;
};

class CommandHistory {
public:
    // `limit` = maximum number of undoable steps kept (oldest dropped first).
    explicit CommandHistory(std::size_t limit = 500);

    // Applies and records the command. On failure nothing is recorded and the
    // redo stack is kept.
    Result<void> execute(std::unique_ptr<Command> command);
    // Returns false if there is nothing to undo.
    bool undo();
    // Re-applies the next command; error if nothing to redo or apply() fails.
    Result<void> redo();

    [[nodiscard]] bool canUndo() const noexcept { return index_ > 0; }
    [[nodiscard]] bool canRedo() const noexcept { return index_ < commands_.size(); }
    [[nodiscard]] std::string undoLabel() const;
    [[nodiscard]] std::string redoLabel() const;
    [[nodiscard]] std::size_t undoCount() const noexcept { return index_; }
    [[nodiscard]] std::size_t redoCount() const noexcept { return commands_.size() - index_; }
    [[nodiscard]] std::size_t limit() const noexcept { return limit_; }

    // "Clean" = the document matches the last saved state.
    [[nodiscard]] bool isClean() const noexcept { return cleanIndex_ == index_; }
    void markClean();
    // Drops all history; the current state becomes clean.
    void clear();

    // Called after every change of history state (execute/undo/redo/clean/clear).
    void setChangedCallback(std::function<void()> callback) { onChanged_ = std::move(callback); }

private:
    void notify() const {
        if (onChanged_) onChanged_();
    }

    std::vector<std::unique_ptr<Command>> commands_;
    std::size_t index_ = 0;                      // number of applied commands
    std::optional<std::size_t> cleanIndex_ = 0;  // nullopt: saved state no longer reachable
    std::size_t limit_;
    std::function<void()> onChanged_;
};

}  // namespace studio::core
