; Test advanced split cases
; Tests: canBeEmpty, isMustMatch, findMustAppearIndices

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)
(declare-fun z () String)

; Test 1: Split with optional prefix
; "abc" must appear after optional (d)*
; x ++ "a" ++ y in (d)* ++ "a" ++ (e)*
(assert (str.in_re (str.++ x "a" y)
    (re.++ (re.* (str.to_re "d")) (str.to_re "a") (re.* (str.to_re "e")))))

; Test 2: Multiple unique chars - should pick first valid split point
; z in "b" ++ (c)* ++ "d"
(assert (str.in_re z
    (re.++ (str.to_re "b") (re.* (str.to_re "c")) (str.to_re "d"))))

(check-sat)
(exit)
