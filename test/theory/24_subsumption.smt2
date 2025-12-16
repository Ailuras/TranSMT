; Test: Subsumption detection for Kleene star patterns
; [a]* ⊆ [a|b]* - should detect containment
(set-logic QF_SLIA)

(declare-fun x () String)

(assert (str.in_re x (re.* (str.to_re "a"))))
(assert (str.in_re x (re.* (re.union (str.to_re "a") (str.to_re "b")))))

(check-sat)
(exit)
