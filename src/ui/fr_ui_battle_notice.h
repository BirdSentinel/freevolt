#pragma once
#include <cstdint>
#include <string>

// Ownership comes from the host's replicated game state; the display clock is local.
class BattleNotice {
  public:
    void reset() {
        owner_ = -2;
        until_ = 0;
        name_.clear();
    }
    void update(int owner, const std::string& name, std::uint64_t now) {
        if (owner != owner_) {
            owner_ = owner;
            name_ = name;
            until_ = now + 3000;
        }
    }
    bool visible(std::uint64_t now) const {
        return owner_ == -1 || (owner_ >= 0 && now < until_);
    }
    bool unclaimed() const {
        return owner_ == -1;
    }
    const std::string& name() const {
        return name_;
    }

  private:
    int owner_ = -2;
    std::uint64_t until_ = 0;
    std::string name_;
};
