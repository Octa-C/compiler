#pragma once

namespace octac::semantic {

    /**
     * @brief How control can leave a statement: a set of the bits below.
     */
    using Outcomes = unsigned;

    inline constexpr Outcomes Next = 1U;       ///< control goes on to the next statement
    inline constexpr Outcomes Returns = 2U;    ///< a return leaves the function
    inline constexpr Outcomes Breaks = 4U;     ///< a break leaves the loop or caseof
    inline constexpr Outcomes Continues = 8U;  ///< a continue goes to the next iteration

    /**
     * @brief Gives the outcomes of two statements that run one after the other.
     *
     * The second statement only runs when the first one lets control go on, so its outcomes
     * count only then.
     *
     * @param first The outcomes of the first statement.
     * @param second The outcomes of the second statement.
     * @return The outcomes of the pair.
     */
    inline Outcomes sequence(Outcomes first, Outcomes second) {
        if ((first & Next) == 0) {
            return first;
        }
        return (first & ~Next) | second;
    }

    /**
     * @brief Gives the outcomes of an `until` or `for` loop, whose body may not run.
     *
     * @param body The outcomes of the body.
     * @return Next, and Returns when the body returns.
     */
    inline Outcomes testedFirst(Outcomes body) {
        return Next | (body & Returns);
    }

    /**
     * @brief Gives the outcomes of a `do ... until` loop, whose body runs once.
     *
     * @param body The outcomes of the body.
     * @return Returns when the body returns, and Next when the body can reach the condition.
     */
    inline Outcomes testedLast(Outcomes body) {
        const bool ends = (body & (Next | Breaks | Continues)) != 0;
        return (body & Returns) | (ends ? Next : 0U);
    }

    /**
     * @brief Gives the outcomes of a caseof arm, where a break leaves the caseof.
     *
     * @param arm The outcomes of the statements of the arm.
     * @return The outcomes with Breaks turned into Next.
     */
    inline Outcomes leaveArm(Outcomes arm) {
        const bool breaks = (arm & Breaks) != 0;
        return (arm & ~Breaks) | (breaks ? Next : 0U);
    }

}  // namespace octac::semantic
