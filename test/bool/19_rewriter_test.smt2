; Test Rewriter normalization

(set-logic QF_SLIA)
(declare-fun x () String)

; Nested concat - should be flattened
(assert (str.in_re x (re.++ (re.++ (str.to_re "a") (str.to_re "b")) (str.to_re "c"))))

; Nested union - should be flattened
(assert (str.in_re x (re.union (re.union (str.to_re "d") (str.to_re "e")) (str.to_re "f"))))

; Empty strings in concat - should be removed
(assert (str.in_re x (re.++ (str.to_re "") (str.to_re "g") (str.to_re ""))))

; Consecutive Kleene stars - should be merged
(assert (str.in_re x (re.++ (re.* (str.to_re "h")) (re.* (str.to_re "h")))))

(check-sat)
(exit)
