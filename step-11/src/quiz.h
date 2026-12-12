/*
 * Quiz client: the question is on the projector, the answer is on your wrist.
 *
 *   hacktor/quiz/question     "<qid> <n_options> <time_limit_ms>"   to all
 *   hacktor/quiz/answer/<id>  "<qid> <choice> <reaction_ms>"        from a watch
 *   hacktor/quiz/result/<id>  "<qid> <correct 0|1> <points> <rank>" to one watch
 *   hacktor/quiz/end          "<winner_id>"                         to all
 *
 * The screen splits into four coloured quadrants:
 *
 *        A | B        choice 0 | 1
 *       ---+---
 *        C | D        choice 2 | 3
 */

#ifndef HACKTOR_QUIZ_H_
#define HACKTOR_QUIZ_H_

/* Build the (hidden) quiz screen and subscribe to the quiz topics. */
void quiz_init(void);

#endif /* HACKTOR_QUIZ_H_ */
