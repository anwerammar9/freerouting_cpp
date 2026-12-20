#pragma once

// Port of app.freerouting.management.BoardLoader: loads the board of a routing job from its input when
// the job has none yet (the DRC path of Freerouting.main).
//
// Java reads job.input (a BoardFileDetails with the bytes and the detected format). BoardFileDetails is
// not ported (T709); the C++ job holds the input path, so the file is read here and its format detected
// the way Java's RoutingJob.setInputFromFile does: from the content, else from the extension.

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::management {

class BoardLoader
{
public:
    BoardLoader() = delete;

    /** Java loadBoardIfNeeded(job): true when the job has a board afterwards. */
    static bool load_board_if_needed(core::RoutingJob& p_job);
};

} // namespace freerouting::management
