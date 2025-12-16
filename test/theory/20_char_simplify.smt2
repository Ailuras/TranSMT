; Test character-based simplification
; x is constrained to only contain 'a' and 'b'
; So the second constraint on x should be simplified

(set-logic QF_SLIA)
(declare-fun x () String)

; This constraint limits x to only contain 'a' or 'b'
(assert (str.in_re x (re.* (re.union (str.to_re "a") (str.to_re "b")))))

; This constraint has 'a', 'b', 'c', 'd' - but x can only have 'a', 'b'
; So it should be simplified to remove 'c' and 'd' options
(assert (str.in_re x (re.union 
    (str.to_re "a")
    (str.to_re "b")
    (str.to_re "c")
    (str.to_re "d")
)))

(check-sat)
(exit)
