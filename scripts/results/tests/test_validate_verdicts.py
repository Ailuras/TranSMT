from __future__ import annotations

import unittest

from scripts.results.validate_verdicts import (
    ATTRIBUTION_PROFILES,
    marginal_producers,
    parse_statistics,
    rule_evidence,
)


class VerdictValidationTests(unittest.TestCase):
    def test_each_ordered_contrast_has_one_marginal_producer(self) -> None:
        formula_id = "case"
        for expected_producer, (enabled, disabled) in ATTRIBUTION_PROFILES.items():
            tables = {
                profile: {formula_id: {"status": "SAT"}}
                for profiles in ATTRIBUTION_PROFILES.values()
                for profile in profiles
            }
            for profile in tables:
                tables[profile][formula_id]["status"] = "SAT"
            tables[disabled][formula_id]["status"] = "UNKNOWN"
            self.assertEqual(
                marginal_producers(formula_id, "SAT", tables),
                [expected_producer],
            )

    def test_parse_statistics_keeps_transmt_integer_counters(self) -> None:
        statistics = parse_statistics(
            """sat
(:time 0.01
 :transmt-factor-consumed 1
 :transmt-pcp-kgram-conflict 1)
"""
        )
        self.assertEqual(
            statistics,
            {
                "transmt-factor-consumed": 1,
                "transmt-pcp-kgram-conflict": 1,
            },
        )

    def test_rule_evidence_requires_consumption_and_specific_counter(self) -> None:
        rule_id, accepted = rule_evidence(
            "factor",
            "PCP",
            "UNSAT",
            {
                "transmt-factor-consumed": 1,
                "transmt-pcp-kgram-abstractions": 1,
                "transmt-pcp-kgram-conflict": 1,
            },
        )
        self.assertEqual(rule_id, "pcp-4gram-flow-conflict")
        self.assertTrue(accepted)

        _rule_id, accepted = rule_evidence(
            "factor",
            "PCP",
            "UNSAT",
            {
                "transmt-factor-consumed": 1,
                "transmt-pcp-kgram-abstractions": 1,
            },
        )
        self.assertFalse(accepted)

    def test_local_rule_id_lists_observed_lemma_classes(self) -> None:
        rule_id, accepted = rule_evidence(
            "local",
            "SplitSMT",
            "UNSAT",
            {
                "transmt-local-consumed": 1,
                "transmt-generated-lemmas": 2,
                "transmt-delete-count-lemmas": 1,
                "transmt-local-length-lemmas": 1,
            },
        )
        self.assertEqual(
            rule_id,
            "guarded-deletion-count+literal-length-monotonicity",
        )
        self.assertTrue(accepted)


if __name__ == "__main__":
    unittest.main()
