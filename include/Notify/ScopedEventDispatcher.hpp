#pragma once

#include "Notify/EventDispatcherConfig.hpp"
#include "Notify/EventDispatcher.hpp"
#include "Notify/EventHandle.hpp"

#include <algorithm>

NOTIFY_NAMESPACE_BEGIN

class ScopedEventDispatcher
{
public:
  ScopedEventDispatcher() = default;
  ScopedEventDispatcher(EventDispatcher& dispatcher) : m_Dispatcher(&dispatcher) {}

  ~ScopedEventDispatcher() { Release(); }

  ScopedEventDispatcher(const ScopedEventDispatcher&)            = delete;
  ScopedEventDispatcher& operator=(const ScopedEventDispatcher&) = delete;

  ScopedEventDispatcher(ScopedEventDispatcher&& other) noexcept
    : m_Dispatcher(other.m_Dispatcher), m_IDs(std::move(other.m_IDs))
  {
    other.m_Dispatcher = nullptr;
  }

  ScopedEventDispatcher& operator=(ScopedEventDispatcher&& other) noexcept
  {
    if (this != &other)
    {
      Release();

      m_Dispatcher       = other.m_Dispatcher;
      other.m_Dispatcher = nullptr;
      m_IDs              = std::move(other.m_IDs);
    }

    return *this;
  }

  void Release()
  {
    if (m_Dispatcher)
    {
      for (const auto& [id, type] : m_IDs) {
        m_Dispatcher->Unbind(id);
      }

      m_Dispatcher = nullptr;
      m_IDs.clear();
    }
  }

  template <typename EventType>
  EventDispatcher::ListenerID Bind(const std::function<void(const EventType&)>& callback)
  {
    if (m_Dispatcher) {
      const EventDispatcher::ListenerID id = m_Dispatcher->Bind(callback);
      m_IDs.emplace_back(id, EventDispatcher::GetEventTypeID<EventType>());
      return id;
    }

    return EventDispatcher::InvalidListenerID;
  }

  void Unbind(const EventDispatcher::ListenerID& id)
  {
    if (m_Dispatcher)
    {
      const auto itr = std::lower_bound(m_IDs.begin(), m_IDs.end(), id,
      [](const std::pair<EventDispatcher::ListenerID, EventDispatcher::EventTypeID>& entry, EventDispatcher::ListenerID value) {
        return entry.first < value;
      });

      if (itr != m_IDs.end() && itr->first == id) {
        m_IDs.erase(itr);
        m_Dispatcher->Unbind(id);
      }
    }
  }

  template <typename EventType>
  void Trigger(const EventType& event)
  {
    if (m_Dispatcher) {
      m_Dispatcher->Trigger(event);
    }
  }

  template <typename EventType>
  void Queue(const EventType& event)
  {
    if (m_Dispatcher) {
      m_Dispatcher->Queue(event);
    }
  }

  void Flush()
  {
    if (m_Dispatcher) {
      m_Dispatcher->Flush();
    }
  }

  void Clear()
  {
    if (m_Dispatcher) { 
      for (const auto& [id, type] : m_IDs) { m_Dispatcher->Unbind(id); }
    }

    m_IDs.clear();
  }

  template <typename EventType>
  void Clear()
  {
    if (m_Dispatcher)
    {
      for (const auto& [id, type] : m_IDs) {
        if (type == EventDispatcher::GetEventTypeID<EventType>()) { m_Dispatcher->Unbind(id); }
      }

      m_IDs.erase(
        std::remove_if(m_IDs.begin(), m_IDs.end(), [](const auto& entry) { return entry.second == EventDispatcher::GetEventTypeID<EventType>(); }),
        m_IDs.end()
      );
    }
  }

  [[nodiscard]] bool IsValid() const { return m_Dispatcher != nullptr; }
  [[nodiscard]] EventDispatcher* GetDispatcher() const { return m_Dispatcher; }

private:
  EventDispatcher* m_Dispatcher = nullptr;

  // m_IDs is kept in ascending order by virtue of IDs being monotonically
  // incrementing and always inserted via push_back. This invariant must be
  // maintained for binary search in 'Unbind' to be correct.
  std::vector<std::pair<EventDispatcher::ListenerID, EventDispatcher::EventTypeID>> m_IDs;
};

inline ScopedEventDispatcher EventDispatcher::CreateScopedDispatcher()
{
  return ScopedEventDispatcher(*this);
}

NOTIFY_NAMESPACE_END