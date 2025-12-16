; Test split lemma generation
; x ++ "a" ++ y in (b)* ++ "a" ++ (c)*
; "a" is unique, should split into: x in (b)* AND y in (c)*

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

; Constraint with unique char "a" in the middle
(assert (str.in_re (str.++ x "a" y) 
    (re.++ (re.* (str.to_re "b")) (str.to_re "a") (re.* (str.to_re "c")))))

(check-sat)
(exit)
