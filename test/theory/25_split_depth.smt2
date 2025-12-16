; Test: Variable splitting safeguards
; Simple test that should not crash
(set-logic QF_SLIA)

(declare-fun x () String)

; Simple pattern without complex regex  
(assert (str.in_re x (str.to_re "a")))

(check-sat)
(exit)
