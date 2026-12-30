// What each surface is made of. scene.metal decides the colour. String and Peg take the string's number.
#ifndef BL_PAINTS
#define BL_PAINTS
enum { Board=1, Bone, Fret, Pearl, Side, Lacquer, Metal, Top, Binding, String=10, Dark=16, Guard, Cream, Cap,
       Skin=20, Sleeve, Cuff, CuffBand, Peg=24, Pick=30, RestingPick };
// The name of each in assets/models.json. The strings are "steel", or "nylon" on a ukulele.
static const char *const paintNames[32]={"","fingerboard","bone","nickel","pearl","rosewood","lacquer","chrome","spruce","binding",
    "steel","steel","steel","steel","steel","steel","ebony","shell","cream","chrome","skin","linen","cuff","trim",
    "chrome","chrome","chrome","chrome","chrome","chrome","pick","pick"};
#endif
