#pragma once

namespace freerouting::management {

/**
 * Port of app.freerouting.management.jobs.ThreadActionListener: notified when the autorouter of a
 * job starts, is aborted or finishes (Java HeadlessBoardManager.autorouterListener).
 */
class ThreadActionListener
{
public:
    virtual ~ThreadActionListener() = default;

    virtual void autorouter_started() = 0;
    virtual void autorouter_aborted() = 0;
    virtual void autorouter_finished() = 0;
};

} // namespace freerouting::management
