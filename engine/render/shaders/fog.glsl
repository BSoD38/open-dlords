// What a point keeps of its own colour in a fog that it is `along` into.
float fog_left(float start, float end, float along) {
    if (along <= start || end < start) {
        return 1.0;
    }
    return end > start ? clamp(1.0 - (along - start) / (end - start), 0.0, 1.0) : 0.0;
}
