#pragma once

namespace freerouting::datastructures {

/**
 * Port of app.freerouting.datastructures.IdGenerator: creates unique identification numbers
 * (an interface; the board's implementation is board::ItemIdGenerator).
 */
class IdGenerator
{
public:
    virtual ~IdGenerator() = default;

    /** Java newId(): a new unique identification number. */
    virtual int new_id() = 0;

    /** Java maxGeneratedId(): the biggest identification number generated so far. */
    virtual int max_generated_id() const = 0;
};

} // namespace freerouting::datastructures
