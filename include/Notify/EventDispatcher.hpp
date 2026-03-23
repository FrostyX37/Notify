#pragma once

#include "Notify/EventDispatcherConfig.hpp"

#include <cstdint>
#include <unordered_map>
#include <functional>
#include <string_view>
#include <mutex>
#include <vector>

NOTIFY_NAMESPACE_BEGIN

class EventHandle;
class ScopedEventDispatcher;

class EventDispatcher
{
public:
  using EventTypeID = uint32_t;
  using ListenerID = uint64_t;
  using EventCallback = std::function<void(const void*)>;

  static constexpr ListenerID InvalidListenerID = 0;

public:
  EventDispatcher() = default;
  ~EventDispatcher() = default;

  template <typename EventType>
  ListenerID Bind(const std::function<void(const EventType&)>& callback)
  {
    std::lock_guard lock(m_ListenerMutex);

    m_Listeners[GetEventTypeID<EventType>()][m_NextListenerID] = [callback](const void* raw) { callback(*static_cast<const EventType*>(raw)); };
    m_ListenerIndex[m_NextListenerID] = GetEventTypeID<EventType>();

    return m_NextListenerID++;
  }

  template <typename EventType>
  [[nodiscard]] EventHandle BindScoped(const std::function<void(const EventType&)>& callback);

  [[nodiscard]] ScopedEventDispatcher CreateScopedDispatcher();

  void Unbind(const ListenerID& id)
  {
    std::lock_guard lock(m_ListenerMutex);
    if (const auto type = m_ListenerIndex.find(id); type != m_ListenerIndex.end())
    {
      if (const auto type_callbacks = m_Listeners.find(type->second); type_callbacks != m_Listeners.end()) {
        type_callbacks->second.erase(id);
      }

      m_ListenerIndex.erase(type);
    }
  }

  template <typename EventType>
  void Trigger(const EventType& event)
  {
    std::unordered_map<ListenerID, EventCallback> snapshot;
    {
      std::lock_guard lock(m_ListenerMutex);
      const auto itr = m_Listeners.find(GetEventTypeID<EventType>());
      if (itr == m_Listeners.end()) {
        return; 
      }

      snapshot = itr->second;
    }

    for (const auto& [id, callback] : snapshot) {
      callback(&event);
    }
  }

  template <typename EventType>
  void Queue(const EventType& event)
  {
    std::lock_guard lock(m_QueueMutex);
    m_EventQueue.emplace_back([this, event]() { Trigger<EventType>(event); });
  }

  void Flush()
  {
    std::vector<std::function<void()>> queue;
    {
      std::lock_guard lock(m_QueueMutex);
      std::swap(queue, m_EventQueue);
    }

    for (const auto& callback : queue) {
      callback();
    }
  }

  void Clear()
  {
    {
      std::lock_guard lock(m_ListenerMutex);
      m_Listeners.clear();
      m_ListenerIndex.clear();
    }

    {
      std::lock_guard lock(m_QueueMutex);
      m_EventQueue.clear();
    }
  }

  template <typename EventType>
  void Clear()
  {
    constexpr EventTypeID type_id = GetEventTypeID<EventType>();

    std::lock_guard lock(m_ListenerMutex);
    if (const auto itr = m_Listeners.find(type_id); itr != m_Listeners.end()) {
      m_Listeners.erase(itr);
    }

    std::vector<ListenerID> to_remove;
    for (const auto& [listenerID, type] : m_ListenerIndex) {
      if (type == type_id) { to_remove.push_back(listenerID); }
    }

    for (const ListenerID id : to_remove) {
      m_ListenerIndex.erase(id);
    }
  }

  template <typename T>
  static constexpr EventTypeID GetEventTypeID() {
    #if defined(_MSC_VER)
      constexpr std::string_view sig = __FUNCSIG__;
    #elif defined(__clang__) || defined(__GNUC__)
      constexpr std::string_view sig = __PRETTY_FUNCTION__;
    #else
      #error "Unsupported compiler: provide a type-name string equivalent"
    #endif

    uint32_t hash = 2166136261u;
    for (const char c : sig) {
      hash = (hash ^ static_cast<uint32_t>(c)) * 16777619u;
    }

    return hash;
  }

private:
  std::mutex m_ListenerMutex;
  std::unordered_map<EventTypeID, std::unordered_map<ListenerID, EventCallback>> m_Listeners;
  std::unordered_map<ListenerID, EventTypeID> m_ListenerIndex;
  ListenerID m_NextListenerID = 1;

  std::mutex m_QueueMutex;
  std::vector<std::function<void()>> m_EventQueue;
};

NOTIFY_NAMESPACE_END

#include "Notify/EventHandle.hpp"
#include "Notify/ScopedEventDispatcher.hpp"