; Test布尔层面的恒真式：使用同一个 regex constraint 的正负
; (A or (not A)) where A is (str.in_re x R)

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (or 
    (str.in_re x (re.* (str.to_re "a")))
    (not (str.in_re x (re.* (str.to_re "a"))))
))

(check-sat)
(exit)
