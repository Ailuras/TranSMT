; Test Comment module readability

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)
(declare-fun z () String)

; Regex constraint
(assert (str.in_re x (re.* (str.to_re "a"))))

; Negated regex
(assert (not (str.in_re y (re.++ (str.to_re "b") (str.to_re "c")))))

; String equality
(assert (= x (str.++ y z)))

; Length constraints
(assert (>= (str.len x) 5))
(assert (<= (str.len y) 10))

; Complex regex
(assert (str.in_re z (re.union 
    (re.* (str.to_re "a"))
    (re.+ (str.to_re "b"))
)))

(check-sat)
(exit)
