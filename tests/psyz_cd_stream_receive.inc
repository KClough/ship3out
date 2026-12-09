static void replace_stream(void)
{
    StSetStream(1,0,UINT32_MAX,NULL,NULL);
}

static void receive_dump(void)
{
    emit(StEmu_Idx);emit((uint32_t)ship_cd_stream_state);
    pointer((uintptr_t)ship_cd_stream_header);pointer((uintptr_t)StRingBase);
    emit(StFunc1==replace_stream);emit(StFunc2==replace_stream);
    raw(receive_source,RECEIVE_BYTES+2*GUARD);
}

