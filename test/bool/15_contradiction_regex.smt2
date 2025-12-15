; Test布尔层面的矛盾：使用同一个 regex constraint 的正负
; (A and (not A)) where A is (str.in_re x R)

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (and
    (str.in_re x (re.* (str.to_re "a")))
    (not (str.in_re x (re.* (str.to_re "a"))))
))

(check-sat)
(exit)
