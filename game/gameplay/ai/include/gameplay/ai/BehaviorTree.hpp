#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace gameplay::ai {

enum class BTStatus : uint8_t {
    Success = 0,
    Failure = 1,
    Running = 2
};

template <typename Blackboard>
class BTNode {
public:
    virtual ~BTNode() = default;
    virtual BTStatus Tick(Blackboard& bb) = 0;
};

template <typename Blackboard>
class BTSelector final : public BTNode<Blackboard> {
public:
    void AddChild(std::unique_ptr<BTNode<Blackboard>> child) {
        m_children.push_back(std::move(child));
    }

    BTStatus Tick(Blackboard& bb) override {
        for (auto& child : m_children) {
            const BTStatus st = child->Tick(bb);
            if (st != BTStatus::Failure) {
                return st;
            }
        }
        return BTStatus::Failure;
    }

private:
    std::vector<std::unique_ptr<BTNode<Blackboard>>> m_children;
};

template <typename Blackboard>
class BTSequence final : public BTNode<Blackboard> {
public:
    void AddChild(std::unique_ptr<BTNode<Blackboard>> child) {
        m_children.push_back(std::move(child));
    }

    BTStatus Tick(Blackboard& bb) override {
        for (auto& child : m_children) {
            const BTStatus st = child->Tick(bb);
            if (st != BTStatus::Success) {
                return st;
            }
        }
        return BTStatus::Success;
    }

private:
    std::vector<std::unique_ptr<BTNode<Blackboard>>> m_children;
};

template <typename Blackboard>
class BTCondition final : public BTNode<Blackboard> {
public:
    explicit BTCondition(std::function<bool(const Blackboard&)> pred)
        : m_pred(std::move(pred)) {}

    BTStatus Tick(Blackboard& bb) override {
        return m_pred(bb) ? BTStatus::Success : BTStatus::Failure;
    }

private:
    std::function<bool(const Blackboard&)> m_pred;
};

template <typename Blackboard>
class BTAction final : public BTNode<Blackboard> {
public:
    explicit BTAction(std::function<BTStatus(Blackboard&)> fn)
        : m_fn(std::move(fn)) {}

    BTStatus Tick(Blackboard& bb) override {
        return m_fn(bb);
    }

private:
    std::function<BTStatus(Blackboard&)> m_fn;
};

} // namespace gameplay::ai
