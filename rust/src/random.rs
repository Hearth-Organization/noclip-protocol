//! AZ::SimpleLcgRandom, bit for bit (the C++ game's flicker and flashlight timing use it).

#[derive(Clone, Debug, PartialEq)]
pub struct Lcg(u64);

const MASK: u64 = (1u64 << 48) - 1;

impl Lcg {
    /// SetSeed: the seed XOR 0x5DEECE66D, 48 bits.
    pub fn new(seed: u64) -> Lcg {
        Lcg((seed ^ 0x5_DEEC_E66D) & MASK)
    }

    /// Getu32Random.
    pub fn next_u32(&mut self) -> u32 {
        self.0 = self.0.wrapping_mul(0x5_DEEC_E66D).wrapping_add(0xB) & MASK;
        (self.0 >> 16) as u32
    }

    /// GetRandomFloat: [0, 1).
    pub fn float(&mut self) -> f32 {
        f32::from_bits(0x3F80_0000 | (self.next_u32() & 0x7F_FFFF)) - 1.0
    }

    pub fn range(&mut self, low: f32, high: f32) -> f32 {
        low + (high - low) * self.float()
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn floats_stay_in_range_and_repeat_for_the_same_seed() {
        let (mut a, mut b) = (super::Lcg::new(1337), super::Lcg::new(1337));
        for _ in 0..1000 {
            let x = a.float();
            assert!((0.0..1.0).contains(&x));
            assert_eq!(x, b.float());
        }
    }
}
