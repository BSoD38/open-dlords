// The fraction of its own colour that a point in fog keeps, at distance or depth `along`.
float fog_factor(float start, float end, float along) {
    if (along <= start || end < start) {
        return 1.0;
    }
    return end > start ? clamp(1.0 - (along - start) / (end - start), 0.0, 1.0) : 0.0;
}
