/*
 * ============================================================================
 * Brief    : UOJ Multi-Pass Judger
 * Author   : emertyst
 * Version  : v2.0
 * Modified : 2026-12-09
 * ----------------------------------------------------------------------------
 * Features:
 *   1. Multi-Pass & Hybrid Judging: Supports a configurable max number of
 *      passes (`passes`). Each pass can be independently set to `standard` or
 *      `interactive`, enabling mixed standard and online interactive rounds
 *      within the same test point.
 *   2. Inter-Pass Data Flow: The raw test input is fed directly into Pass 1.
 *      For subsequent passes, the checker or interactor writes the next input
 *      via `tout.open("nextpass.in")`. An empty file ends the test point
 *      normally; a non-empty file after the final pass results in WA.
 *   3. Time Limit Modes (`time_limit_type`):
 *      - each : Per-pass time limit; reported time is the max across passes
 *               (default).
 *      - sum  : Cumulative time limit; reported time is the sum across
 *               passes, terminating immediately with TLE once exceeded.
 *   4. Full Compatibility: Supports per-language time/memory limits, input
 *      validation (Validator), partial scoring (minimum across passes), Extra
 *      Tests, Sample Tests, and ACM mode (`acm_mode`).
 *   5. Enhanced Reporting: Displays I/O only for the final pass while
 *      summarizing per-pass verdicts and resource usage.
 *
 * Relevant problem.conf Options:
 *   use_builtin_judger off
 *   passes <k>                     // Max number of passes (default: 1)
 *   time_limit_type <each|sum>     // Time limit mode (default: each)
 *   communication_type <type>      // Default pass mode: standard/interactive
 *   communication_type_<i> <type>  // Override mode for pass i
 *   acm_mode <on|off>              // Enable/disable ACM scoring mode
 * ----------------------------------------------------------------------------
 * Changelog:
 *   [2026-12-09] v2.0 - emertyst
 *     - Refactored into a DOMjudge-like multi-pass architecture, removing
 *       `send` and `transport`. Both `chk` (standard mode) and `interactor`
 *       (interactive mode) now write next-pass input via `tout`.
 *     - Added per-pass mode configuration in `problem.conf`.
 *     - Added `each`/`sum` time limit modes, max-pass overflow checks, and
 *       per-language time/memory limit support.
 *     - Fixed an `acm_mode` scoring bug when Extra Tests are present.
 *     - Restricted test detail I/O display to the last pass, with per-pass
 *       time/memory summaries and multi-pass collapsing.
 *
 *   [2026-04-15] v1.0 - emertyst
 *     - Implemented all four standard/interactive combinations for 2-pass
 *       judging (without dynamic configuration via `problem.conf`).
 *     - Required `transport` to extract contestant output in Pass 1; Pass 2
 *       interactive mode was scored directly by `interactor`.
 *     - Added `acm_mode` scoring logic.
 *     - Changed test detail display to show I/O only for the last pass.
 *
 *   [Original] v0.0 - UOJ
 *     - Implemented basic 2-pass communication using `send` and `transport`.
 *     - Validated Pass 2 contestant output using `chk`.
 *     - Displayed input, output, and verdict for both passes in test details.
 * ============================================================================
 */

#include "uoj_judger.h"

struct MultiPassPointInfo {
    int num;
    int scr;
    int ust;
    int usm;
    string info_str;
    string time_limit_type;
    vector<PointInfo> passes;

    MultiPassPointInfo(int num, const string &time_limit_type = "each")
        : num(num), scr(100), ust(-1), usm(-1), info_str("Accepted"),
          time_limit_type(time_limit_type) {}

    MultiPassPointInfo(const PointInfo &p, const string &time_limit_type = "each")
        : num(p.num), scr((int)p.scr), ust(p.ust), usm(p.usm), info_str(p.info),
          time_limit_type(time_limit_type) {
        passes.push_back(p);
    }

    void add_pass_info(const PointInfo &p) {
        passes.push_back(p);

        if (p.ust >= 0) {
            if (ust == -1) {
                ust = p.ust;
            } else if (time_limit_type == "each") {
                ust = max(ust, p.ust);
            } else {
                ust += p.ust;
            }
        }

        if (p.usm >= 0) {
            usm = max(usm, p.usm);
        }

        if ((int)p.scr == 0) {
            scr = 0;
            info_str = p.info;
        } else if (scr > 0) {
            scr = min(scr, (int)p.scr);
            info_str = (scr == 100) ? "Accepted" : "Acceptable Answer";
        }
    }

    void set_failed(const string &_info_str, const string &extra_res = "") {
        scr = 0;
        info_str = _info_str;
		if (!passes.empty()) {
			passes.back().info = _info_str;
			if (!extra_res.empty()) {
				if (!passes.back().res.empty()) {
					passes.back().res += "\n";
				}
				passes.back().res += extra_res;
			}
		}
    }
};

string pass_info(const int &p, const PointInfo &po) {
    string res = "Pass " + vtos(p) + ": " + po.info;
    if (po.ust >= 0 && po.usm >= 0) {
        res += " (" + vtos(po.ust) + "ms, " + vtos(po.usm) + "KB)";
    } else if (po.ust >= 0) {
        res += " (" + vtos(po.ust) + "ms)";
    }
    return res;
}

void add_point_info(const MultiPassPointInfo &info) {
    if (info.num >= 0) {
        if (info.ust != -1) {
            tot_time += info.ust;
        }
        if (info.usm != -1) {
            max_memory = max(max_memory, info.usm);
        }
    }

    tot_score += info.scr;

    details_out << "<test num=\"" << info.num << "\""
                << " score=\"" << info.scr << "\""
                << " info=\"" << htmlspecialchars(info.info_str) << "\""
                << " time=\"" << info.ust << "\""
                << " memory=\"" << info.usm << "\">" << endl;
	
	if (!info.passes.empty()) {
		string res_tag;
		bool valid = info.info_str != "Invalid Input" &&
					 info.info_str != "Judgment Failed" &&
             		 info.info_str != "Judgement Failed" &&
					 info.info_str.compare(0, 9, "Validator") != 0;
		bool accepted = info.info_str == "Accepted" || info.info_str == "Acceptable Answer";
		if (accepted) {
			if (info.passes.size() > 5) {
				res_tag = "Pass 1-" + vtos(info.passes.size()) + ": Accepted";
			} else {
                for (int i = 0; i < info.passes.size(); ++i) {
                    if (!res_tag.empty()) {
                        res_tag.push_back('\n');
                    }
				    res_tag += pass_info(i + 1, info.passes[i]);
                }
			}
		} else {
			if (info.passes.size() > 6) {
				res_tag = "Pass 1-" + vtos(info.passes.size() - 1) + ": Accepted\n"
						+ pass_info(info.passes.size(), info.passes.back());
			} else if (valid) {
				for (int i = 0; i < info.passes.size(); ++i) {
                    if (!res_tag.empty()) {
                        res_tag.push_back('\n');
                    }
				    res_tag += pass_info(i + 1, info.passes[i]);
                }
			}
		}
		if (!res_tag.empty())
			details_out << "<res>" << htmlspecialchars(res_tag) << "</res>" << endl;
		const PointInfo &last_pass = info.passes.back();
		if (!last_pass.in.empty())
			details_out << "<in>" << htmlspecialchars(last_pass.in) << "</in>" << endl;
		if (!last_pass.out.empty())
			details_out << "<out>" << htmlspecialchars(last_pass.out) << "</out>" << endl;
		if (!last_pass.res.empty()) {
			if (valid) {
				string prefix = "[Pass " + vtos(info.passes.size()) + "] ";
				details_out << "<res>" << htmlspecialchars(prefix + last_pass.res) << "</res>" << endl;
			} else {
				details_out << "<res>" << htmlspecialchars(last_pass.res) << "</res>" << endl;
			}
		}
			
	}
    details_out << "</test>" << endl;
}

void reset_file(const string &file_name) {
    ofstream fout(file_name, ios::trunc);
    if (!fout) {
        end_judge_judgement_failed("Reset File Failed: " + file_name);
    }
}
void copy_file(const string &src_path, const string &dst_path) {
    if (executef("cp -f %s %s", escapeshellarg(src_path).c_str(),
                 escapeshellarg(dst_path).c_str()) != 0) {
        end_judge_judgement_failed("Copy File Failed: " + src_path + " -> " + dst_path);
    }
}
bool is_file_empty(const string &file_name) {
	return file_preview(file_name, 1).empty();
}

RunCheckerResult run_checker_with_tout(
    const RunLimit &limit, const string &program_name,
    const string &input_file_name, const string &output_file_name,
    const string &answer_file_name, const string &tout_file_name) {

    RunResult ret =
        run_program((result_path + "/run_checker_result.txt").c_str(), "/dev/null", "/dev/null",
                    (result_path + "/checker_error.txt").c_str(), limit,
                    ("--add-readable=" + input_file_name).c_str(),
                    ("--add-readable=" + output_file_name).c_str(),
                    ("--add-readable=" + answer_file_name).c_str(),
                    ("--add-writable=" + tout_file_name).c_str(),
                    ("--type=" + conf_str("chk_run_type", "default")).c_str(), program_name.c_str(),
                    realpath(input_file_name).c_str(), realpath(output_file_name).c_str(),
                    realpath(answer_file_name).c_str(), NULL);

    return RunCheckerResult::from_file(result_path + "/checker_error.txt", ret);
}

MultiPassPointInfo multipass_test_point(string name, const int &num, const int &passes, TestPointConfig tpc = TestPointConfig()) {
    tpc.auto_complete(num);
    tpc.limit = conf_run_limit(num, RL_DEFAULT);
    tpc.limit = conf_run_limit(conf_str("answer_language"), num, tpc.limit);
	string time_limit_type = conf_str("time_limit_type", "each");

	if (time_limit_type != "each" && time_limit_type != "sum") {
		end_judge_judgement_failed("Unknown Time Limit Type: " + time_limit_type);
	}

    string thispass_file_name = work_path + "/thispass.in";
    string nextpass_file_name = work_path + "/nextpass.in";
	reset_file(thispass_file_name);
	reset_file(nextpass_file_name);
    
    if (tpc.validate_input_before_test) {
        RunValidatorResult val_ret = run_validator(
            tpc.input_file_name,
            conf_run_limit("validator", 0, RL_VALIDATOR_DEFAULT),
            conf_str("validator"));
        if (val_ret.type != runp::RS_AC) {
            return PointInfo(num, 0, -1, -1,
                             "Validator " + info_str(val_ret.type),
                             file_preview(tpc.input_file_name), "",
                             "");
        } else if (!val_ret.succeeded) {
            return PointInfo(num, 0, -1, -1,
                             "Invalid Input",
                             file_preview(tpc.input_file_name), "",
                             val_ret.info);
        }
    }

	MultiPassPointInfo info(num, time_limit_type);
	copy_file(tpc.input_file_name, nextpass_file_name);

    for (int i = 1; i <= passes && !is_file_empty(nextpass_file_name); ++i) {
		copy_file(nextpass_file_name, thispass_file_name);
		reset_file(nextpass_file_name);

        string type = conf_str("communication_type", i, conf_str("communication_type", "standard"));
        if (type == "standard") {
			reset_file(tpc.output_file_name);

			RunResult res = run_submission_program(
				thispass_file_name, tpc.output_file_name, tpc.limit, name);

			if (res.type != runp::RS_AC) {
				info.add_pass_info(PointInfo(num, 0, res.ust, res.usm, info_str(res.type),
					file_preview(thispass_file_name), file_preview(tpc.output_file_name), ""));
				break;
			}

			RunCheckerResult cres = run_checker_with_tout(
				conf_run_limit("checker", num, RL_CHECKER_DEFAULT), conf_str("checker"),
				thispass_file_name, tpc.output_file_name, tpc.answer_file_name, nextpass_file_name);
			
			if (cres.type != runp::RS_AC) {
				info.add_pass_info(PointInfo(num, 0, res.ust, res.usm, "Checker " + info_str(cres.type),
					file_preview(thispass_file_name), file_preview(tpc.output_file_name), cres.info));
				break;
			}

			string pass_info_str;
			if (cres.scr == 0) {
				pass_info_str = info_str(runp::RS_WA);
			} else if (cres.scr == 100) {
				pass_info_str = info_str(runp::RS_AC);
			} else {
				pass_info_str = "Acceptable Answer";
			}

			info.add_pass_info(PointInfo(num, cres.scr, res.ust, res.usm, pass_info_str,
				file_preview(thispass_file_name), file_preview(tpc.output_file_name), cres.info));
        } else if (type == "interactive") {
			string real_output_file_name = tpc.output_file_name + ".real_input.txt";
			string real_input_file_name = tpc.output_file_name + ".real_output.txt";
			reset_file(real_input_file_name);
			reset_file(real_output_file_name);

			RunProgramConfig irpc = RunProgramConfig();
			irpc.writable_file_names.push_back(nextpass_file_name);
			RunSimpleInteractionResult ret = run_simple_interaction(
				thispass_file_name, tpc.answer_file_name,
				real_input_file_name, real_output_file_name,
				tpc.limit, conf_run_limit("interactor", num, RL_INTERACTOR_DEFAULT),
				name, RunProgramConfig(), irpc);

			if (ret.ires.type != runp::RS_AC) {
				info.add_pass_info(PointInfo(num, 0, -1, -1, "Interactor " + info_str(ret.ires.type),
					file_preview(real_input_file_name), file_preview(real_output_file_name), ret.ires.info));
				break;
			}
			if (ret.res.type != runp::RS_AC) {
				info.add_pass_info(PointInfo(num, 0, ret.res.ust, ret.res.usm, info_str(ret.res.type),
					file_preview(real_input_file_name), file_preview(real_output_file_name), ""));
				break;
			}

			string pass_info_str;
			if (ret.ires.scr == 0) {
				pass_info_str = info_str(runp::RS_WA);
			} else if (ret.ires.scr == 100) {
				pass_info_str = info_str(runp::RS_AC);
			} else {
				pass_info_str = "Acceptable Answer";
			}

			info.add_pass_info(PointInfo(num, ret.ires.scr, ret.res.ust, ret.res.usm, pass_info_str,
				file_preview(real_input_file_name), file_preview(real_output_file_name), ret.ires.info));
        } else {
            end_judge_judgement_failed("Unknown Communication Type on pass " + vtos(i) + ": " + type);
        }

		if (info.scr == 0) {
			break;
		}
		if (time_limit_type == "sum" && info.ust > tpc.limit.time * 1000) {
			info.set_failed(info_str(runp::RS_TLE),
                      "Total time limit exceeded (" + vtos(info.ust) + "ms / " +
                      vtos(tpc.limit.time * 1000) + "ms).");
			break;
		}
    }

	if (info.scr > 0 && !is_file_empty(nextpass_file_name)) {
		info.set_failed(info_str(runp::RS_WA),
			"Exceeded max passes (" + vtos(passes) + ")");
	}

	return info;
}

void ordinary_test() {
    int n = conf_int("n_tests", 10);
    int m = conf_int("n_ex_tests", 0);
    int passes = conf_int("passes", 1);

    report_judge_status_f("Compiling");
    RunCompilerResult c_ret = compile("answer");
    if (!c_ret.succeeded) {
        end_judge_compile_error(c_ret);
    }

    bool passed = true;
    for (int i = 1; i <= n; i++) {
        report_judge_status_f("Judging Test #%d", i);
        MultiPassPointInfo po = multipass_test_point("answer", i, passes);
        if (po.scr != 100) {
            passed = false;
        }
        po.scr = (int)scale_score(po.scr, conf_int("point_score", i, 100 / n));
        add_point_info(po);
        if (!passed && conf_is("acm_mode", "on")) {
            tot_score = 0;
            break;
        }
    }

    if (passed) {
        tot_score = 100;
        for (int i = 1; i <= m; i++) {
            report_judge_status_f("Judging Extra Test #%d", i);
            MultiPassPointInfo po = multipass_test_point("answer", -i, passes);
            if (po.scr != 100) {
                po.num = -1;
                po.info_str = "Extra Test Failed : " + po.info_str + " on " + vtos(i);
                if (conf_is("acm_mode", "on")) {
					po.scr = 0;
					tot_score = 0;
				} else {
					po.scr = -3;
				}
                add_point_info(po);
                end_judge_ok();
            }
        }
        if (m != 0) {
            PointInfo po(-1, 0, -1, -1, "Extra Test Passed", "", "", "");
            add_point_info(po);
        }
    }
    end_judge_ok();
}

void sample_test() {
    report_judge_status_f("Compiling");
    RunCompilerResult c_ret = compile("answer");
    if (!c_ret.succeeded) {
        end_judge_compile_error(c_ret);
    }

    int n = conf_int("n_sample_tests", 0);
    int passes = conf_int("passes", 1);
    bool passed = true;
    for (int i = 1; i <= n; i++) {
        report_judge_status_f("Judging Sample Test #%d", i);
        MultiPassPointInfo po = multipass_test_point("answer", -i, passes);
        po.num = i;
        if (po.scr != 100) {
            passed = false;
        }
        po.scr = (int)scale_score(po.scr, 100 / n);
        add_point_info(po);
    }
    if (passed) {
        tot_score = 100;
    }
    end_judge_ok();
}

int main(int argc, char **argv) {
    judger_init(argc, argv);

    if (conf_is("test_sample_only", "on")) {
        sample_test();
    } else {
        ordinary_test();
    }

    return 0;
}
