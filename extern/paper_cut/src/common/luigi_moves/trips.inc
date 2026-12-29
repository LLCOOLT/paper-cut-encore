/* Included by port/src/common/luigi_partners_pc.c. */
/* --- A friend's trips across the stage ---
 * MovePosition (and Jump/DivePosition) never turn a unit, so a friend went home backwards, still facing the foe or
 * Luigi. Turned toward the spot first, as Mario's partners do before a trip (CalculateFaceDirection on the x), and
 * back to the foes once there (ResetFaceDirection). */

/* call as a child: turns the friend toward x = LW(0); LW(15) is overwritten */
EVT_BEGIN(portSlFriendFaceTo)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(0), LW(2), 1, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    RETURN
EVT_END()

/* call as a child: turned toward his place, he runs home at his set move speed (pose set by the caller), then faces
   the foes again; LW(0)-LW(2) end as his home position, LW(15) is overwritten */
EVT_BEGIN(portSlFriendGoHome)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL_CHILD(portSlFriendFaceTo)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    RETURN
EVT_END()
