fn main()
{
	println!("Hello rust from embedded linux");
	let mut counter = 0;
	
	for _ in 0..5
	{
		counter += 1;
		println!("Counter: {}",counter);
	}

}
