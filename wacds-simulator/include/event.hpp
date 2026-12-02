#pragma once

#include <memory>
#include <string>

enum class EventType {
    TASK_ARRIVAL,
    CPU_QUANTUM_EXPIRED,
    CPU_PHASE_COMPLETED,
    DISK_IO_COMPLETED,
    PERIODIC_TICK
};

inline std::string event_type_to_string(EventType type) {
    switch (type) {
        case EventType::TASK_ARRIVAL:         return "TASK_ARRIVAL";
        case EventType::CPU_QUANTUM_EXPIRED:  return "CPU_QUANTUM_EXPIRED";
        case EventType::CPU_PHASE_COMPLETED:  return "CPU_PHASE_COMPLETED";
        case EventType::DISK_IO_COMPLETED:    return "DISK_IO_COMPLETED";
        case EventType::PERIODIC_TICK:        return "PERIODIC_TICK";
    }
    return "UNKNOWN";
}

struct Task;

struct Event {
    double timestamp_ms;
    EventType type;
    std::shared_ptr<Task> task;
    int core_id = -1; // -1 if not tied to a specific CPU core
    
    // Comparator for priority queue (min-heap by timestamp)
    bool operator>(const Event& other) const {
        return timestamp_ms > other.timestamp_ms;
    }
};
