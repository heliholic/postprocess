/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of RFX Firmware.
 *
 * Copyright (C) 2026 Rotorflight Project.
 *
 * RFX Firmware is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * RFX Firmware is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <https://www.gnu.org/licenses/>.
 */

/*
 * The record format, and why the channel exists at all, are in events.h.
 * This is the emitting end.
 *
 * The C++ library headers come first, before CppUTest defines `new` as a
 * macro — the same order test/target/main.cpp uses.
 */

#include <cstdarg>
#include <cstdio>

#include <CppUTest/CommandLineTestRunner.h>
#include <CppUTest/MemoryLeakWarningPlugin.h>
#include <CppUTest/TestFailure.h>
#include <CppUTest/TestOutput.h>
#include <CppUTest/TestRegistry.h>
#include <CppUTest/TestResult.h>

#include "core/common/core.h"
#include "core/modules/itm/itm.h"

#include "events.h"

namespace {

/* Stated here and in TER in the board's cpputest.cfg; a mismatch is a run
 * that reports nothing and times out. */
constexpr size_t eventPort = 15U;

/* Sized for the longest record that carries no free text — FIN's six counts —
 * with room for a path in ERR. A longer path is truncated, which costs a
 * diagnostic detail and never a record. */
constexpr size_t recordMax = 160U;

/* Counts cross as `unsigned long`: size_t is unsigned int on this ABI, so
 * printing it as one would need a cast the compiler calls useless. */
using Count = unsigned long;

__attribute__((format(printf, 1, 2)))
void emit(const char *format, ...)
{
    char record[recordMax];

    va_list args;
    va_start(args, format);
    const int written = std::vsnprintf(record, sizeof(record), format, args);
    va_end(args);

    if (written > 0) {
        /* vsnprintf answers with the length it *would* have written, so anything
        * at or past the buffer means the record was truncated — and truncation
        * takes the trailing newline with it, which would run two records into
        * one. Frame it again. */
        size_t count = static_cast<size_t>(written);
        if (count >= sizeof(record)) {
            count = sizeof(record) - 1U;
            record[count - 1U] = '\n';
        }

        ITM_SendBuf(eventPort, record, count);
    }
}

/*
 * TestResult calls each of these hooks unconditionally; it is the base class's
 * own implementations that test the verbosity level. The records therefore
 * describe a run the same way whether or not -v was passed, and a wrapper
 * never has to ask for a flag to be able to follow along.
 *
 * A test that a filter excludes reaches none of them — TestRegistry::
 * runAllTests() only starts the ones that will run — so TST means a test the
 * board actually began.
 */
class ItmEventOutput final : public TestOutput
{
public:
    void printCurrentTestStarted(const UtestShell& test) override
    {
        emit("TST %s %s\n",
             test.getGroup().asCharString(),
             test.getName().asCharString());
    }

    void printFailure(const TestFailure& failure) override
    {
        /* The file, not the message: the message is multi-line free text, and
         * it is already on its way to the console in full. What the record
         * adds is the attribution — which test, and where. */
        emit("ERR %lu %s\n",
             static_cast<Count>(failure.getFailureLineNumber()),
             failure.getFileName().asCharString());
    }

    void printCurrentTestEnded(const TestResult&) override
    {
        emit("END\n");
    }

    void printTestsEnded(const TestResult& result) override
    {
        emit("FIN %lu %lu %lu %lu %lu %lu\n",
             static_cast<Count>(result.getFailureCount()),
             static_cast<Count>(result.getTestCount()),
             static_cast<Count>(result.getRunCount()),
             static_cast<Count>(result.getCheckCount()),
             static_cast<Count>(result.getIgnoredCount()),
             static_cast<Count>(result.getFilteredOutCount()));
    }

    /* The report itself belongs to the console output this one is composited
     * with. Both are pure virtual, so both have to be here. */
    void printBuffer(const char *) override {}
    void flush() override {}
};

/*
 * The seam. CommandLineTestRunner::parseArguments() reaches
 * createConsoleOutput() on every branch it can take, so an override here is
 * carried by the run whichever way its arguments went — including the one
 * where they are rejected and it prints usage instead.
 */
class EventTestRunner final : public CommandLineTestRunner
{
public:
    EventTestRunner(int argc, const char *const *argv, TestRegistry *registry)
        : CommandLineTestRunner(argc, argv, registry)
    {
    }

protected:
    TestOutput* createConsoleOutput() override
    {
        /* The composite owns both halves and deletes them, and the runner
         * deletes the composite. */
        CompositeTestOutput *outputs = new CompositeTestOutput();
        outputs->setOutputOne(CommandLineTestRunner::createConsoleOutput());
        outputs->setOutputTwo(new ItmEventOutput());
        return outputs;
    }
};

} /* namespace */

int runTests(int argc, const char *const *argv)
{
    /*
     * What CommandLineTestRunner::RunAllTests() does, with the runner above in
     * place of the base class it constructs directly. The memory leak plugin
     * is part of that sequence rather than an extra: leaving it out would run
     * the suite with no leak detection at all, and quietly.
     */
    /*
     * Before the runner, not from printTestsStarted(): the runner can refuse
     * its arguments and return without ever starting a suite, and that run
     * still ends with EXT. RUN ahead of everything is what lets the wrapper
     * treat an EXT with no RUN in front of it as a stray rather than a
     * verdict — a distinction a lossy channel needs it to be able to make.
     */
    emit("RUN\n");

    ConsoleTestOutput backupOutput;

    MemoryLeakWarningPlugin memLeakWarn(DEF_PLUGIN_MEM_LEAK);
    memLeakWarn.destroyGlobalDetectorAndTurnOffMemoryLeakDetectionInDestructor(true);
    TestRegistry::getCurrentRegistry()->installPlugin(&memLeakWarn);

    int result = 0;
    {
        EventTestRunner runner(argc, argv, TestRegistry::getCurrentRegistry());
        result = runner.runAllTestsMain();
    }

    if (result == 0) {
        backupOutput << memLeakWarn.FinalReport(0);
    }

    TestRegistry::getCurrentRegistry()->removePluginByName(DEF_PLUGIN_MEM_LEAK);

    return result;
}

void reportExit(int status)
{
    /*
     * Three times, because this one record is the difference between a run
     * that reported and a run the wrapper waits out to its timeout — and this
     * board's trace path loses about a byte a run (docs/on-target-tests.md).
     * A lost byte costs the record it lands in and the first byte of the next,
     * so a third copy is what makes the verdict survive one; the wrapper takes
     * the first copy it can read and ignores the rest.
     */
    for (int copy = 0; copy < 3; copy++) {
        emit("EXT %d\n", status);
    }
}
