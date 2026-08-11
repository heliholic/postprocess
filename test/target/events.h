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

#pragma once

/// The run's control plane: structured records on ITM stimulus port 15,
/// decoded by test/target/target_test.py.
///
/// Separate from the report a human reads, which is CppUTest's own console
/// text on ports 0 and 1 (test/target/syscalls.c). These records say which
/// test is running, which failed, and — with the last of them — that the run
/// is over and what its verdict is. Nothing halts the core to deliver them,
/// so they cost the run no time and stop nothing: the wrapper is what ends
/// OpenOCD, once it has seen the last record.
///
/// Port 15 keeps the channel clear of the low ports firmware writes its own
/// tracing to. Both ends state the number: here, and TER in the board's
/// cpputest.cfg, which must enable the bit or every record is discarded.
///
/// The records, newline-framed, fields separated by single spaces:
///
///     RUN                                     the image began the run
///     TST <group> <name>                      a test started
///     ERR <line> <file>                       a failure in the running test
///     END                                     the running test ended
///     FIN <fail> <tests> <ran> <checks> <ign> <filt>    the suite's tally
///     EXT <status>                            the run is over; the verdict
///
/// Group and test names come from `TEST(Group, Name)` tokens and can hold no
/// space; the one free-text field, a path, is last and takes the rest of the
/// line. A decoder ignores tags it does not know, so a record can be added
/// without breaking one that predates it.
///
/// The channel is lossy — this board's trace path drops about one byte a run,
/// which costs the record it lands in. Every record here is therefore either
/// repeatable or expendable: `EXT` is sent more than once, and losing any of
/// the others costs a line of the wrapper's summary and nothing else.

/// Run the suite, emitting the records above beside the console report.
/// `RUN` comes first, before the runner has looked at its arguments, so every
/// run that ends with `EXT` has one in front of it — including one the runner
/// refuses outright.
///
/// Returns what CppUTest's own CommandLineTestRunner::RunAllTests() returns:
/// the failure count, or nonzero for a run it refused to start.
int runTests(int argc, const char *const *argv);

/// Emit `EXT`, the last record of the run. Called after the runner returns,
/// so it reports every way the run can end — including one the runner refused,
/// where no suite ever started and no other record was emitted.
void reportExit(int status);
