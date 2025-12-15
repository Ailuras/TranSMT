; Test IMPLIES conversion
; (A => B) should convert to (not A) or B

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (=> (= (str.len x) 5) (str.in_re x (str.to_re "abc"))))

(check-sat)
(exit)
