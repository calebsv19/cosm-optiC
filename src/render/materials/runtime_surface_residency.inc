/* Serialized preparation only. Discard high levels after linearization,
 * before allocating a pyramid. Preserve the core box kernel's rounding.
 * A forward pass writes exclusively over consumed source texels. */
static void sampling_reduce(float *rgba, unsigned w, unsigned h, unsigned skip) {
    for (unsigned level=0; level<skip; ++level) {
        for (unsigned y=0; y<h/2; ++y)
            for (unsigned x=0; x<w/2; ++x)
                for (unsigned c=0; c<4; ++c) {
                    double sum=0;
                    for (unsigned j=0; j<2; ++j)
                        for (unsigned i=0; i<2; ++i)
                            sum+=rgba[((2*y+j)*w+2*x+i)*4+c]*.25;
                    rgba[(y*(w/2)+x)*4+c]=(float)sum;
                }
        w/=2;
        h/=2;
    }
}
