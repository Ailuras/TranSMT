; Test 6: Mixed Theory Atoms
; Expected: Both String and Int atoms registered correctly

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun n () Int)

(assert (and
    (= (str.len x) n)
    (>= n 0)
    (<= n 100)
    (str.in_re x (str.to_re "abc"))
))

(check-sat)
(exit)
