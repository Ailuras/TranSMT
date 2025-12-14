; Test 2: AND Decomposition into Multiple Clauses
; Expected: 3 unit clauses generated, 3 atoms registered

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (and 
    (= (str.len x) 5)
    (= (str.len y) 3)
    (str.in_re x (re.++ (str.to_re "a") (re.* (str.to_re "b"))))
))

(check-sat)
(exit)
