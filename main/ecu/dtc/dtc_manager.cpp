#include "dtc_manager.hpp"

#include "dtc_raw_flags.hpp"

bool DTCManager::update(const Datalink::EcuTelemetryData &data)
{
    DtcRawFlags::Bytes bytes{};
    if (!DtcRawFlags::extract(data, bytes))
    {
        // Invalid transport does not erase previous bytes; no new mapping.
        changed_ = false;
        return false;
    }

    update_flags(bytes);
    return true;
}

void DTCManager::update_flags(const DtcMapper::Bytes &flags)
{
    changed_ = !valid_ || flags != raw_;
    if (changed_)
    {
        raw_ = flags;
        ++revision_;
    }
    valid_ = true;
}

DTCManager::Snapshot DTCManager::snapshot() const
{
    Snapshot result{};
    result.raw = raw_;
    result.valid = valid_;
    result.revision = revision_;
    result.active_flag_count = valid_ ? DtcMapper::count_set_bits(raw_) : 0;
    return result;
}
