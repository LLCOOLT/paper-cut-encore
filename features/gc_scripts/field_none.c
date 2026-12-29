/* The halves of the Pixls' files that work on the field (their field abilities and gates) are not run by this game yet: its battles only
 * use the moves. These functions of the GameCube game's field are what those halves name; nothing calls them. A field ability that comes
 * to this game takes its functions out of here. (No headers: each only has to be there.) */
#define NOTHING(name) \
    void* name(void); \
    void* name(void) { return 0; }
#define NO_NUMBER(name) \
    float name(void); \
    float name(void) { return 0.0f; }

NOTHING(effKemuri2Entry) NOTHING(effKemuriEntry) NOTHING(effOnpuN64Entry) NOTHING(effRippleEntry)
NOTHING(effSleepEntry) NOTHING(effStardustEntry) NOTHING(portSparkOnceEntry)
NOTHING(fbatNpcTalkCheck) NOTHING(getScreenPoint) NOTHING(hitCheckFilter) NOTHING(hitGetAttr) NOTHING(itemForceGet) NOTHING(itemHitCheck)
NOTHING(itemSetPosition) NOTHING(keyGetStickX) NOTHING(keyGetStickY) NOTHING(marioChgPose) NOTHING(marioChkJump) NOTHING(marioGetPtr)
NOTHING(marioKeyOff) NOTHING(marioKeyOn) NOTHING(marioStSystemLevel) NOTHING(movePos) NOTHING(npcGetWorkPtr) NOTHING(npcNearDistCheck)
NOTHING(npcStartForOneEvent) NOTHING(npcStopForOneEvent) NOTHING(portMobjGetWork) NOTHING(pouchGetHammerLv) NOTHING(psndClearFlag)
NOTHING(psndGetFlag) NOTHING(psndSetFlag) NO_NUMBER(toMovedir) NO_NUMBER(toMovedir2)
NOTHING(pixlEmitBlast) NOTHING(pixlEmitBreath) NOTHING(pixlEmitHide) NOTHING(pixlEmitShellHit) NOTHING(pixlEmitShellReach)
NOTHING(pixlEmitSpinJump) NOTHING(pixlFieldAnchor) NOTHING(pixlFieldAnim) NOTHING(pixlFieldAnimDone) NO_NUMBER(pixlFieldDir)
NOTHING(pixlFieldFx) NOTHING(pixlFieldFxSet) NOTHING(pixlFirstStrike) NOTHING(pixlGateHide) NOTHING(pixlGateHit) NOTHING(pixlGateNear)
NOTHING(pixlGateReward) NOTHING(pixlMarioFx) NOTHING(pixlMarioScale) NOTHING(pixlMarioSmallBody) NOTHING(pixlMarioSpeed) NOTHING(pixlPadHeld)
NOTHING(pixlPadPressed) NOTHING(pixlPing) NOTHING(pixlStateSet)
NOTHING(portFlip3dFlipped) NOTHING(portFlip3dReady) NOTHING(portFlip3dToggle) NOTHING(portTattleMapTag)
NOTHING(portTattleTag)
