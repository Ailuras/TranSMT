(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)
(declare-fun z () String)

; R1 = [a-z]*
; R2 = [a-c]*
; R3 = (a|b)*

(assert (str.in_re x (re.* (re.range "a" "z"))))
(assert (str.in_re y (re.* (re.union (re.range "a" "c") (str.to_re "d")))))
(assert (str.in_re z (re.* (re.union (str.to_re "a") (str.to_re "b")))))

; Subsumption check: x in R3 implies x in R1? Yes.
; But here we want to test if tool handles intersections efficiently.

(assert (str.in_re x (re.* (str.to_re "a"))))
(assert (= x y))
(assert (= y z))

; This implies x, y, z must be in intersection of their regexes.
; x in a*
; y in [a-d]*
; z in (a|b)*
; x=y=z => x must be in a* AND [a-d]* AND (a|b)* => x in a*
; (since a* subset of others)

(check-sat)
