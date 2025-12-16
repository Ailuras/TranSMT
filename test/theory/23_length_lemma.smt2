; Test length constraint lemmas
; For x in (ab)* ++ "c" ++ (de)*
; Should generate: len(x) - 1 >= 0 AND (len(x) - 1) mod 2 == 0

(set-logic QF_SLIA)
(declare-fun x () String)

; x in (ab)* ++ "c" 
; bias = 1 (for "c"), base = 2 (for "ab")
; Expected: len(x) >= 1 AND (len(x) - 1) mod 2 == 0
(assert (str.in_re x 
    (re.++ (re.* (str.to_re "ab")) (str.to_re "c"))))

; y in "prefix" ++ (xyz)*
; bias = 6, base = 3
(declare-fun y () String)
(assert (str.in_re y
    (re.++ (str.to_re "prefix") (re.* (str.to_re "xyz")))))

(check-sat)
(exit)
