#pragma once

#include "Notify/EventDispatcherConfig.hpp"
#include "Notify/EventDispatcher.hpp"

NOTIFY_NAMESPACE_BEGIN

class EventHandle
{
public:
  EventHandle() = default;
  EventHandle(EventDispatcher& dispatcher, EventDispatcher::ListenerID id) : m_Dispatcher(&dispatcher), m_ID(id) {}

  ~EventHandle() { Release(); }

  EventHandle(const EventHandle&)            = delete;
  EventHandle& operator=(const EventHandle&) = delete;

  EventHandle(EventHandle&& other) noexcept
    : m_Dispatcher(other.m_Dispatcher), m_ID(other.m_ID)
  {
    other.m_Dispatcher = nullptr;
    other.m_ID = 0;
  }

  EventHandle& operator=(EventHandle&& other) noexcept
  {
    if (this != &other)
    {
      Release();
      m_Dispatcher = other.m_Dispatcher;
      m_ID         = other.m_ID;
      other.m_Dispatcher = nullptr;
      other.m_ID         = 0;
    }

    return *this;
  }

  void Release()
  {
    if (m_Dispatcher && m_ID != 0)
    {
      m_Dispatcher->Unbind(m_ID);
      m_Dispatcher = nullptr;
      m_ID = 0;
    }
  }

  [[nodiscard]] bool IsValid() const { return m_Dispatcher != nullptr && m_ID != 0; }
  [[nodiscard]] EventDispatcher::ListenerID GetID() const { return m_ID; }
  [[nodiscard]] EventDispatcher* GetDispatcher() const { return m_Dispatcher; }

private:
  EventDispatcher* m_Dispatcher = nullptr;
  EventDispatcher::ListenerID m_ID = 0;
};

template <typename EventType>
EventHandle EventDispatcher::BindScoped(const std::function<void(const EventType&)>& callback)
{
  return EventHandle(*this, Bind<EventType>(callback));
}

NOTIFY_NAMESPACE_END